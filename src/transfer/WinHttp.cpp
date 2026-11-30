#include "Transfer.h"
#include <windows.h>
#include <winhttp.h>
#include <array>
#include <limits>
#include <stdexcept>

namespace transfer
{
namespace
{
void Check(BOOL result, const char* operation)
{
    if (!result) throw std::runtime_error(std::string(operation) + ": Win32 " + std::to_string(GetLastError()));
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
}
Response FetchWinHttp(const Request& request, const Sink& sink)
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
    const InternetHandle session(WinHttpOpen(L"AtomDL/0.6", request.noProxy ? WINHTTP_ACCESS_TYPE_NO_PROXY :
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    const int timeout = static_cast<int>(request.timeoutMs);
    Check(WinHttpSetTimeouts(session, timeout, timeout, timeout, timeout), "WinHttpSetTimeouts");
    const InternetHandle connection(WinHttpConnect(session, host.c_str(), url.nPort, 0));
    const InternetHandle handle(WinHttpOpenRequest(connection, request.method.c_str(), path.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, url.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0));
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
        size, size, 0), "WinHttpSendRequest");
    Check(WinHttpReceiveResponse(handle, nullptr), "WinHttpReceiveResponse");
    Response response;
    response.incremental = true;
    DWORD status = 0, statusSize = sizeof(status);
    Check(WinHttpQueryHeaders(handle, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX), "HTTP status");
    response.status = status;
    if (request.range && status != 206) throw std::runtime_error("Server did not honor HTTP byte range");
    DWORD headerSize = 0;
    WinHttpQueryHeaders(handle, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX,
        nullptr, &headerSize, WINHTTP_NO_HEADER_INDEX);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) Check(FALSE, "HTTP headers size");
    response.headers.resize(headerSize / sizeof(wchar_t));
    Check(WinHttpQueryHeaders(handle, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX,
        response.headers.data(), &headerSize, WINHTTP_NO_HEADER_INDEX), "HTTP headers");
    response.headers.resize(headerSize / sizeof(wchar_t));
    std::array<char, 65536> buffer{};
    for (;;)
    {
        DWORD count = 0;
        Check(WinHttpReadData(handle, buffer.data(), static_cast<DWORD>(buffer.size()), &count), "WinHttpReadData");
        if (!count) break;
        response.bytes += count;
        if (sink) sink(std::span<const char>(buffer.data(), count));
        else response.body.insert(response.body.end(), buffer.data(), buffer.data() + count);
    }
    if (request.range && response.bytes != request.range->length)
        throw std::runtime_error("Unexpected range length");
    return response;
}
}
