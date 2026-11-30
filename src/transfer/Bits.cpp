#include "Transfer.h"
#include "BitsManager.h"
#include "BitsFetchSupport.h"
#include <bits5_0.h>
#include <bits10_2.h>
#include <array>
#include <algorithm>
#include <fstream>
#include <memory>
#include <sstream>

namespace transfer
{
namespace
{
struct TemporaryFile
{
    std::filesystem::path directory, path;
    TemporaryFile()
    {
        GUID id{};
        bits::Check(CoCreateGuid(&id), "Create temporary directory identifier");
        wchar_t name[40]{};
        if (!StringFromGUID2(id, name, _countof(name)))
            throw std::runtime_error("Format temporary directory identifier");
        directory = std::filesystem::temp_directory_path() / (std::wstring(L"AtomDL-") + name);
        // Reserve the directory atomically and retain ownership until the BITS job
        // is cancelled or completed. Never release a generated filename for reuse.
        if (!std::filesystem::create_directory(directory))
            throw std::runtime_error("Reserve unique BITS directory");
        path = directory / L"payload.bin";
    }
    ~TemporaryFile() { std::error_code error; std::filesystem::remove_all(directory, error); }
};
struct ScopedJob
{
    Microsoft::WRL::ComPtr<IBackgroundCopyJob> job;
    bool completed = false;
    ~ScopedJob() { if (job && !completed) job->Cancel(); }
};
}
Response FetchBits(const Request& request, const Sink& sink, const HeaderSink& headers)
{
    if (!request.body.empty() && !request.bitsUploadReply) throw std::invalid_argument("BITS download jobs do not accept arbitrary request bodies");
    if (request.bitsUploadReply && request.bitsDelivery == BitsDelivery::Temporary)
        throw std::invalid_argument("Temporary delivery applies only to BITS downloads");
    if (request.bitsUploadReply && (request.body.empty() || request.range || request.dynamic))
        throw std::invalid_argument("BITS upload-reply needs a nonempty body and no download options");
    bits::Manager manager;
    TemporaryFile file;
    ScopedJob scoped;
    GUID id{};
    bits::Check(manager.Native()->CreateJob(L"AtomDL fetch", request.bitsUploadReply ? BG_JOB_TYPE_UPLOAD_REPLY : BG_JOB_TYPE_DOWNLOAD, &id, scoped.job.GetAddressOf()), "CreateJob");
    IBackgroundCopyJob* job = scoped.job.Get();
    bits::Check(job->SetPriority(BG_JOB_PRIORITY_FOREGROUND), "SetPriority");
    if (request.noProxy) bits::Check(job->SetProxySettings(BG_JOB_PROXY_USAGE_NO_PROXY, nullptr, nullptr), "SetProxySettings");
    if (request.dynamic)
    {
        Microsoft::WRL::ComPtr<IBackgroundCopyJob5> extended;
        bits::Check(scoped.job.As(&extended), "Job5");
        BITS_JOB_PROPERTY_VALUE value{};
        value.Enable = TRUE;
        bits::Check(extended->SetProperty(BITS_JOB_PROPERTY_DYNAMIC_CONTENT, value), "Dynamic content");
    }
    if (!request.headers.empty())
    {
        Microsoft::WRL::ComPtr<IBackgroundCopyJobHttpOptions> options;
        bits::Check(scoped.job.As(&options), "HTTP options");
        bits::Check(options->SetCustomHeaders(request.headers.c_str()), "SetCustomHeaders");
    }
    if (!request.bitsUploadReply && request.method != L"GET")
    {
        Microsoft::WRL::ComPtr<IBackgroundCopyJobHttpOptions2> options;
        bits::Check(scoped.job.As(&options), "HTTP options2");
        bits::Check(options->SetHttpMethod(request.method.c_str()), "SetHttpMethod");
    }
    if (request.bitsUploadReply)
    {
        std::ofstream upload(file.path, std::ios::binary);
        upload.write(request.body.data(), static_cast<std::streamsize>(request.body.size()));
        upload.close();
        if (!upload) throw std::runtime_error("Write BITS upload file");
    }
    if (request.range)
    {
        Microsoft::WRL::ComPtr<IBackgroundCopyJob3> extended;
        bits::Check(scoped.job.As(&extended), "Job3");
        BG_FILE_RANGE range{request.range->offset, request.range->length};
        bits::Check(extended->AddFileWithRanges(request.url.c_str(), file.path.c_str(), 1, &range), "AddFileWithRanges");
    }
    else bits::Check(job->AddFile(request.url.c_str(), file.path.c_str()), "AddFile");
    Response response;
    std::unique_ptr<detail::Subscription> subscription;
    if (request.bitsCompletion == BitsCompletion::Callback)
        subscription = std::make_unique<detail::Subscription>(job);
    detail::Event cancellation(true);
    const std::stop_callback cancel(request.stop, [&] { SetEvent(cancellation.value); });
    if (request.stop.stop_requested()) throw std::runtime_error("BITS request cancelled");
    bits::Check(job->Resume(), "Resume");
    const ULONGLONG deadline = GetTickCount64() + request.timeoutMs;
    if (subscription)
    {
        // Terminal callbacks do not perform I/O or COM calls. The waiting caller
        // handles the job and reads data outside the BITS callback thread.
        const bool notified = detail::WaitChange(*subscription->state, cancellation.value, deadline);
        BG_JOB_STATE state{};
        ++response.bitsStateQueries;
        bits::Check(job->GetState(&state), "GetState after callback");
        if (!notified || state != BG_JOB_STATE_TRANSFERRED) detail::ThrowJobError(job, state);
        response.bitsNotifications = subscription->state->terminal.load();
        subscription.reset();
    }
    else
    {
        // Historical comparison control, never used by default.
        for (;;)
        {
            BG_JOB_STATE state{};
            ++response.bitsStateQueries;
            bits::Check(job->GetState(&state), "GetState");
            if (state == BG_JOB_STATE_TRANSFERRED) break;
            if (state == BG_JOB_STATE_ERROR || GetTickCount64() >= deadline)
                detail::ThrowJobError(job, state);
            if (WaitForSingleObject(cancellation.value, 20) == WAIT_OBJECT_0)
                throw std::runtime_error("BITS request cancelled");
        }
    }
    if (request.bitsUploadReply)
    {
        Microsoft::WRL::ComPtr<IBackgroundCopyJob2> extended;
        bits::Check(scoped.job.As(&extended), "Job2");
        BYTE* data = nullptr;
        ULONGLONG length = 0;
        bits::Check(extended->GetReplyData(&data, &length), "GetReplyData");
        const std::unique_ptr<BYTE, decltype(&CoTaskMemFree)> reply(data, CoTaskMemFree);
        response.bytes = length;
        response.contentLength = length;
        if (headers) headers(response);
        if (length)
        {
            const char* first = reinterpret_cast<const char*>(data);
            if (sink) sink(std::span<const char>(first, static_cast<std::size_t>(length)));
            else response.body.assign(first, first + length);
        }
        if (job->Complete() != S_OK) throw std::runtime_error("BITS upload-reply finalization");
        scoped.completed = true;
        return response;
    }
    Microsoft::WRL::ComPtr<IEnumBackgroundCopyFiles> files;
    bits::Check(job->EnumFiles(files.GetAddressOf()), "EnumFiles");
    Microsoft::WRL::ComPtr<IBackgroundCopyFile> entry;
    ULONG fetched = 0;
    bits::Check(files->Next(1, entry.GetAddressOf(), &fetched), "Next file");
    Microsoft::WRL::ComPtr<IBackgroundCopyFile5> extended;
    if (fetched && SUCCEEDED(entry.As(&extended)))
    {
        BITS_FILE_PROPERTY_VALUE value{};
        if (SUCCEEDED(extended->GetProperty(BITS_FILE_PROPERTY_ID_HTTP_RESPONSE_HEADERS, &value)) && value.String)
        {
            response.headers = value.String;
            CoTaskMemFree(value.String);
            std::wistringstream line(response.headers);
            std::wstring protocol;
            unsigned status = 0;
            if (line >> protocol >> status && protocol.starts_with(L"HTTP/")) response.status = status;
        }
    }
    const bool temporary = request.bitsDelivery == BitsDelivery::Temporary;
    std::filesystem::path source = file.path;
    if (temporary)
        source = detail::TemporaryName(entry.Get());
    else
    {
        if (job->Complete() != S_OK) throw std::runtime_error("BITS could not finalize file");
        scoped.completed = true;
    }
    // Use the same read path for both modes. The temporary path remains owned
    // by BITS until the caller finishes reading and cancels the ephemeral job.
    {
        detail::ReadHandle input(source);
        response.contentLength = input.Size();
        if (request.range && *response.contentLength != request.range->length)
            throw std::runtime_error("Unexpected BITS range file length");
        if (headers) headers(response);
        input.Read(0, *response.contentLength, [&](std::span<const char> chunk) {
            if (request.stop.stop_requested()) throw std::runtime_error("BITS request cancelled");
            response.bytes += chunk.size();
            if (sink) sink(chunk);
            else response.body.insert(response.body.end(), chunk.begin(), chunk.end());
        });
    }
    if (temporary)
    {
        bits::Check(job->Cancel(), "Release temporary BITS download");
        scoped.completed = true;
    }
    return response;
}
}
