#include "Transfer.h"
#include <windows.h>
#include <winhttp.h>
#include <array>
#include <limits>
#include <stdexcept>
#include <memory>
#include <mutex>
#include <system_error>
#include <sstream>
#include <chrono>
#include <thread>

namespace transfer
{
namespace
{
void Check(BOOL result, const char* operation)
{
    if (!result) throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), operation);
}
class InternetHandle final
{
public:
    explicit InternetHandle(HINTERNET handle) : handle(handle) { Check(handle != nullptr, "WinHTTP handle"); }
    ~InternetHandle() { WinHttpCloseHandle(handle); }
    InternetHandle(const InternetHandle&) = delete;
    InternetHandle& operator=(const InternetHandle&) = delete;
    operator HINTERNET() const { return handle; }
private:
    HINTERNET handle;
};
class Event final
{
public:
    explicit Event(bool manual = false) : handle(CreateEventW(nullptr, manual, FALSE, nullptr))
    { Check(handle != nullptr, "Create WinHTTP event"); }
    ~Event() { CloseHandle(handle); }
    Event(const Event&) = delete;
    Event& operator=(const Event&) = delete;
    operator HANDLE() const { return handle; }
private:
    HANDLE handle;
};
struct AsyncState
{
    Event completed, closed{true};
    DWORD status = 0, count = 0, error = 0;
    static void CALLBACK Notify(HINTERNET, DWORD_PTR context, DWORD status, LPVOID info, DWORD length)
    {
        if (!context) return;
        auto& state = *reinterpret_cast<AsyncState*>(context);
        if (status == WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING)
        {
            SetEvent(state.closed);
            return;
        }
        if (status != WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE &&
            status != WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE &&
            status != WINHTTP_CALLBACK_STATUS_READ_COMPLETE &&
            status != WINHTTP_CALLBACK_STATUS_REQUEST_ERROR) return;
        state.status = status;
        state.count = length;
        state.error = status == WINHTTP_CALLBACK_STATUS_REQUEST_ERROR ?
            static_cast<WINHTTP_ASYNC_RESULT*>(info)->dwError : 0;
        SetEvent(state.completed);
    }
    void Await(DWORD expected, HANDLE cancellation)
    {
        HANDLE events[] = {cancellation, completed};
        const DWORD wait = WaitForMultipleObjects(2, events, FALSE, INFINITE);
        if (wait == WAIT_OBJECT_0) throw std::system_error(ERROR_CANCELLED, std::system_category(), "WinHTTP cancelled");
        if (wait != WAIT_OBJECT_0 + 1) Check(FALSE, "Wait for WinHTTP");
        if (error) throw std::system_error(static_cast<int>(error), std::system_category(), "WinHTTP callback");
        if (status != expected) throw std::runtime_error("Unexpected WinHTTP callback");
    }
};
class RequestHandle final
{
public:
    RequestHandle(HINTERNET handle, bool asynchronous) : handle(handle)
    {
        Check(handle != nullptr, "WinHttpOpenRequest");
        if (!asynchronous) return;
        try
        {
            state = std::make_unique<AsyncState>();
            DWORD_PTR context = reinterpret_cast<DWORD_PTR>(state.get());
            Check(WinHttpSetOption(handle, WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof(context)), "WinHTTP context");
            if (WinHttpSetStatusCallback(handle, AsyncState::Notify,
                WINHTTP_CALLBACK_FLAG_SENDREQUEST_COMPLETE | WINHTTP_CALLBACK_FLAG_HEADERS_AVAILABLE |
                WINHTTP_CALLBACK_FLAG_READ_COMPLETE | WINHTTP_CALLBACK_FLAG_REQUEST_ERROR |
                WINHTTP_CALLBACK_FLAG_HANDLES, 0) == WINHTTP_INVALID_STATUS_CALLBACK)
                Check(FALSE, "WinHttpSetStatusCallback");
        }
        catch (...)
        {
            WinHttpCloseHandle(handle);
            throw;
        }
    }
    ~RequestHandle()
    {
        if (WinHttpCloseHandle(handle) && state) WaitForSingleObject(state->closed, INFINITE);
    }
    RequestHandle(const RequestHandle&) = delete;
    RequestHandle& operator=(const RequestHandle&) = delete;
    operator HINTERNET() const { return handle; }
    std::unique_ptr<AsyncState> state;
private:
    HINTERNET handle;
};
HINTERNET OpenSession(bool noProxy, bool asynchronous)
{
    return WinHttpOpen(L"AtomDL/0.6", noProxy ? WINHTTP_ACCESS_TYPE_NO_PROXY :
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS,
        asynchronous ? WINHTTP_FLAG_ASYNC : 0);
}
HINTERNET SharedSession(bool noProxy, bool asynchronous)
{
    if (asynchronous)
    {
        if (noProxy) { static const InternetHandle session(OpenSession(true, true)); return session; }
        static const InternetHandle session(OpenSession(false, true)); return session;
    }
    if (noProxy) { static const InternetHandle session(OpenSession(true, false)); return session; }
    static const InternetHandle session(OpenSession(false, false)); return session;
}
}
Response FetchWinHttp(const Request& request, const Sink& sink, const HeaderSink& observer)
{
    URL_COMPONENTS url{};
    url.dwStructSize = sizeof(url);
    url.dwSchemeLength = url.dwHostNameLength = url.dwUrlPathLength = url.dwExtraInfoLength = static_cast<DWORD>(-1);
    Check(WinHttpCrackUrl(request.url.c_str(), 0, 0, &url), "WinHttpCrackUrl");
    if (url.nScheme != INTERNET_SCHEME_HTTP && url.nScheme != INTERNET_SCHEME_HTTPS)
        throw std::invalid_argument("HTTP or HTTPS required");
    const std::wstring host(url.lpszHostName, url.dwHostNameLength);
    std::wstring path = url.dwUrlPathLength ? std::wstring(url.lpszUrlPath, url.dwUrlPathLength) : L"/";
    if (url.dwExtraInfoLength) path.append(url.lpszExtraInfo, url.dwExtraInfoLength);
    path = path.substr(0, path.find(L'#'));
    std::unique_ptr<InternetHandle> isolated;
    if (!request.reuseSession) isolated = std::make_unique<InternetHandle>(OpenSession(request.noProxy, request.asynchronous));
    const HINTERNET session = isolated ? static_cast<HINTERNET>(*isolated) : SharedSession(request.noProxy, request.asynchronous);
    std::array<char, 65536> buffer{};
    const InternetHandle connection(WinHttpConnect(session, host.c_str(), url.nPort, 0));
    const RequestHandle handle(WinHttpOpenRequest(connection, request.method.c_str(), path.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, url.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0), request.asynchronous);
    if (request.enabledProtocols)
    {
        DWORD protocols = *request.enabledProtocols;
        Check(WinHttpSetOption(handle, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &protocols, sizeof(protocols)), "Enable HTTP protocol");
        if (request.requireProtocol && protocols)
        {
            BOOL required = TRUE;
            Check(WinHttpSetOption(handle, WINHTTP_OPTION_HTTP_PROTOCOL_REQUIRED, &required, sizeof(required)), "Require HTTP protocol");
        }
    }
    const int timeout = static_cast<int>(request.timeoutMs);
    Check(WinHttpSetTimeouts(handle, timeout, timeout, timeout, timeout), "WinHttpSetTimeouts");
    Event cancellation(true);
    const std::stop_callback cancel(request.stop, [&] { SetEvent(cancellation); });
    if (request.stop.stop_requested())
        throw std::system_error(ERROR_CANCELLED, std::system_category(), "WinHTTP cancelled");
    std::wstring headers = request.headers;
    if (request.range)
    {
        if (!headers.empty() && !headers.ends_with(L"\r\n")) headers += L"\r\n";
        headers += L"Range: bytes=" + std::to_wstring(request.range->offset) + L"-" +
            std::to_wstring(request.range->offset + request.range->length - 1) + L"\r\n";
    }
    if (request.body.size() > (std::numeric_limits<DWORD>::max)())
        throw std::invalid_argument("Request body exceeds DWORD size");
    const DWORD size = static_cast<DWORD>(request.body.size());
    Check(WinHttpSendRequest(handle, headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(),
        headers.empty() ? 0 : static_cast<DWORD>(headers.size()), size ? const_cast<char*>(request.body.data()) : nullptr,
        size, size, reinterpret_cast<DWORD_PTR>(handle.state.get())), "WinHttpSendRequest");
    if (handle.state) handle.state->Await(WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE, cancellation);
    Check(WinHttpReceiveResponse(handle, nullptr), "WinHttpReceiveResponse");
    if (handle.state) handle.state->Await(WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE, cancellation);
    Response response;
    response.incremental = true;
    DWORD status = 0, statusSize = sizeof(status);
    Check(WinHttpQueryHeaders(handle, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX), "HTTP status");
    response.status = status;
    DWORD protocol = 0, protocolSize = sizeof(protocol);
    if (WinHttpQueryOption(handle, WINHTTP_OPTION_HTTP_PROTOCOL_USED, &protocol, &protocolSize)) response.protocolFlags = protocol;
    if (request.range && status != 206 && !(request.allowFullResponse && status == 200)) throw std::runtime_error("Server did not honor HTTP byte range");
    DWORD headerSize = 0;
    WinHttpQueryHeaders(handle, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX,
        nullptr, &headerSize, WINHTTP_NO_HEADER_INDEX);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) Check(FALSE, "HTTP headers size");
    response.headers.resize(headerSize / sizeof(wchar_t));
    Check(WinHttpQueryHeaders(handle, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX,
        response.headers.data(), &headerSize, WINHTTP_NO_HEADER_INDEX), "HTTP headers");
    response.headers.resize(headerSize / sizeof(wchar_t));
    if (const auto length = Header(response, L"Content-Length")) response.contentLength = std::stoull(*length);
    if (request.range && status == 206)
    {
        const auto value = Header(response, L"Content-Range");
        const std::wstring expected = L"bytes " + std::to_wstring(request.range->offset) + L"-" +
            std::to_wstring(request.range->offset + request.range->length - 1) + L"/";
        if (!value || !value->starts_with(expected)) throw std::runtime_error("Unexpected Content-Range");
    }
    if (observer) observer(response);
    const auto started = std::chrono::steady_clock::now();
    for (;;)
    {
        DWORD count = 0;
        if (request.stop.stop_requested()) throw std::system_error(ERROR_CANCELLED, std::system_category(), "WinHTTP cancelled");
        Check(WinHttpReadData(handle, buffer.data(), static_cast<DWORD>(buffer.size()), handle.state ? nullptr : &count), "WinHttpReadData");
        if (handle.state)
        {
            handle.state->Await(WINHTTP_CALLBACK_STATUS_READ_COMPLETE, cancellation);
            count = handle.state->count;
        }
        if (!count) break;
        response.bytes += count;
        if (request.bytesPerSecond)
        {
            const auto due = started + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                std::chrono::duration<double>(static_cast<double>(response.bytes) / request.bytesPerSecond));
            while (std::chrono::steady_clock::now() < due)
            {
                if (request.stop.stop_requested()) throw std::system_error(ERROR_CANCELLED, std::system_category(), "WinHTTP cancelled");
                std::this_thread::sleep_until((std::min)(due, std::chrono::steady_clock::now() + std::chrono::milliseconds(25)));
            }
        }
        if (sink) sink(std::span<const char>(buffer.data(), count));
        else response.body.insert(response.body.end(), buffer.data(), buffer.data() + count);
    }
    if (request.method != L"HEAD" && status != 204 && status != 304 &&
        response.contentLength && response.bytes != *response.contentLength)
        throw std::runtime_error("Incomplete HTTP response");
    if (request.range && status == 206 && response.bytes != request.range->length)
        throw std::runtime_error("Unexpected range length");
    return response;
}
}
