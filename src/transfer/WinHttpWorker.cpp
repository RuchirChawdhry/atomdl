#include "WinHttpWorker.h"
#include "Transfer.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <algorithm>
#include <limits>
#include <system_error>

namespace transfer
{
namespace
{
std::filesystem::path Partial(const storage::DownloadRecord& record)
{
    return record.destinationPath + L".atomdl-" + std::to_wstring(record.id) + L".part";
}
std::int64_t Now()
{
    FILETIME time{};
    GetSystemTimeAsFileTime(&time);
    ULARGE_INTEGER value{};
    value.LowPart = time.dwLowDateTime;
    value.HighPart = time.dwHighDateTime;
    return static_cast<std::int64_t>(value.QuadPart);
}
struct Interrupted {};
}
WinHttpWorker::WinHttpWorker(std::wstring output) : output(std::move(output))
{
    stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stop) throw std::runtime_error("Create WinHTTP stop event");
    std::promise<void> ready;
    auto started = ready.get_future();
    try
    {
        thread = std::thread(&WinHttpWorker::Run, this, std::move(ready));
        started.get();
    }
    catch (...)
    {
        Stop();
        CloseHandle(stop);
        throw;
    }
}
WinHttpWorker::~WinHttpWorker()
{
    Stop();
    CloseHandle(stop);
}
void WinHttpWorker::Stop()
{
    if (!thread.joinable()) return;
    SetEvent(stop);
    thread.join();
}
void WinHttpWorker::Publish(const storage::DownloadRecord& record)
{
    ipc::CatalogEvent event;
    event.type = ipc::CatalogEventType::Changed;
    event.record = record;
    eventSender->Write(ipc::Encode(event));
}
void WinHttpWorker::Download(storage::DownloadRecord record, std::atomic<Control>& control, std::stop_token cancellation)
{
    const std::filesystem::path part = Partial(record);
    record.status = DownloadStatus::Downloading;
    record.errorCode.reset();
    record.dateModified = Now();
    try
    {
        if (record.winHttpSegments > 1)
        {
            // A segmented file has holes until all ranges complete. Never use its
            // aggregate byte count as a sequential resume checkpoint.
            std::filesystem::remove(part);
            record.downloadedBytes = 0;
            record.totalBytes.reset();
            record.winHttpValidator.clear();
            Request request;
            request.url = record.url;
            request.noProxy = record.url.starts_with(L"http://127.0.0.1:");
            request.stop = cancellation;
            auto last = std::chrono::steady_clock::now();
            const Response result = SegmentedDownload(request, part,
                {record.winHttpSegments, static_cast<std::uint64_t>(record.winHttpBytesPerSecond)},
                [&](std::uint64_t bytes, std::uint64_t total) {
                    record.downloadedBytes = static_cast<std::int64_t>(bytes);
                    record.totalBytes = static_cast<std::int64_t>(total);
                    const auto now = std::chrono::steady_clock::now();
                    if (now - last >= std::chrono::milliseconds(250))
                    {
                        record.dateModified = Now();
                        Publish(record);
                        last = now;
                    }
                });
            if (control.load() != Control::Running) throw Interrupted{};
            if (!MoveFileExW(part.c_str(), record.destinationPath.c_str(), MOVEFILE_WRITE_THROUGH))
                throw std::runtime_error("Finalize segmented download");
            record.downloadedBytes = static_cast<std::int64_t>(result.bytes);
            record.totalBytes = record.downloadedBytes;
            record.status = DownloadStatus::Completed;
            record.dateCompleted = Now();
        }
        else
        {
        std::uint64_t offset = 0;
        if (record.totalBytes && record.downloadedBytes > 0 && !record.winHttpValidator.empty() &&
            record.winHttpValidator.front() == L'"' && std::filesystem::is_regular_file(part))
        {
            offset = (std::min)(static_cast<std::uint64_t>(record.downloadedBytes), std::filesystem::file_size(part));
            if (offset >= static_cast<std::uint64_t>(*record.totalBytes)) offset = 0;
        }
        std::ofstream file;
        Request request;
        request.url = record.url;
        request.noProxy = record.url.starts_with(L"http://127.0.0.1:");
        request.timeoutMs = 15000;
        request.bytesPerSecond = static_cast<std::uint64_t>(record.winHttpBytesPerSecond);
        request.stop = cancellation;
        if (offset)
        {
            request.range = Range{offset, static_cast<std::uint64_t>(*record.totalBytes) - offset};
            request.headers = L"If-Range: " + record.winHttpValidator + L"\r\n";
            request.allowFullResponse = true;
        }
        auto last = std::chrono::steady_clock::now();
        const Response response = Fetch(Engine::WinHttp, request, [&](std::span<const char> chunk) {
            if (control.load() != Control::Running) throw Interrupted{};
            file.write(chunk.data(), static_cast<std::streamsize>(chunk.size()));
            if (!file) throw std::runtime_error("Write WinHTTP partial file");
            record.downloadedBytes += static_cast<std::int64_t>(chunk.size());
            const auto now = std::chrono::steady_clock::now();
            if (now - last >= std::chrono::milliseconds(250))
            {
                file.flush();
                if (!file) throw std::runtime_error("Flush WinHTTP partial file");
                record.dateModified = Now();
                Publish(record);
                last = now;
            }
        }, [&](const Response& metadata) {
            if (metadata.status == 206 && offset)
            {
                const auto etag = Header(metadata, L"ETag");
                const std::wstring expected = L"bytes " + std::to_wstring(offset) + L"-" +
                    std::to_wstring(*record.totalBytes - 1) + L"/" + std::to_wstring(*record.totalBytes);
                if (etag != record.winHttpValidator || Header(metadata, L"Content-Range") != expected)
                    throw std::runtime_error("Range representation changed");
                std::filesystem::resize_file(part, offset);
                record.downloadedBytes = static_cast<std::int64_t>(offset);
                file.open(part, std::ios::binary | std::ios::app);
            }
            else if (metadata.status == 200)
            {
                record.downloadedBytes = 0;
                record.totalBytes = metadata.contentLength ?
                    std::optional<std::int64_t>(static_cast<std::int64_t>(*metadata.contentLength)) : std::nullopt;
                record.winHttpValidator = Header(metadata, L"ETag").value_or(L"");
                file.open(part, std::ios::binary | std::ios::trunc);
            }
            else throw std::runtime_error("Unexpected HTTP response status");
            if (!file) throw std::runtime_error("Open WinHTTP partial file");
            record.dateModified = Now();
            Publish(record);
        });
        file.close();
        if (!file) throw std::runtime_error("Close WinHTTP partial file");
        if (response.status != 200 && response.status != 206) throw std::runtime_error("HTTP download failed");
        if (record.totalBytes && record.downloadedBytes != *record.totalBytes) throw std::runtime_error("Incomplete download");
        if (control.load() != Control::Running) throw Interrupted{};
        if (!MoveFileExW(part.c_str(), record.destinationPath.c_str(), MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Finalize WinHTTP download");
        record.totalBytes = record.downloadedBytes;
        record.status = DownloadStatus::Completed;
        record.dateCompleted = Now();
        }
    }
    catch (const Interrupted&)
    {
        record.status = control.load() == Control::Cancel ? DownloadStatus::Cancelled : DownloadStatus::Paused;
    }
    catch (const std::exception& error)
    {
        OutputDebugStringA(error.what());
        const Control action = control.load();
        record.status = action == Control::Cancel ? DownloadStatus::Cancelled :
            action == Control::Pause ? DownloadStatus::Paused : DownloadStatus::Failed;
        if (record.status == DownloadStatus::Failed) record.errorCode = E_FAIL;
    }
    if (record.status == DownloadStatus::Cancelled || (record.winHttpSegments > 1 && record.status != DownloadStatus::Completed))
    {
        std::error_code error;
        std::filesystem::remove(part, error);
        record.downloadedBytes = 0;
        record.totalBytes.reset();
        record.winHttpValidator.clear();
    }
    control = Control::Done;
    record.dateModified = Now();
    try { Publish(record); }
    catch (const std::exception& error) { OutputDebugStringA(error.what()); }
}
void WinHttpWorker::Run(std::promise<void> ready)
{
    bool started = false;
    struct Task
    {
        std::shared_ptr<std::atomic<Control>> control;
        std::jthread worker;
    };
    std::map<std::int32_t, Task> tasks;
    try
    {
        ipc::DatagramMailbox mailbox;
        mailbox.Open(ipc::WinHttpSlot().c_str());
        eventSender.emplace(output.c_str());
        ready.set_value();
        started = true;
        HANDLE events[] = {stop, mailbox.Event()};
        for (;;)
        {
            const DWORD wait = WaitForMultipleObjects(2, events, FALSE, INFINITE);
            if (wait == WAIT_OBJECT_0) break;
            if (wait != WAIT_OBJECT_0 + 1) throw std::runtime_error("WinHTTP mailbox wait");
            const ipc::TransferCommand command = ipc::DecodeTransferCommand(mailbox.TakeView());
            const auto found = tasks.find(command.record.id);
            if (command.operation == ipc::TransferOp::Start)
            {
                if (found == tasks.end() || found->second.control->load() == Control::Done)
                {
                    if (found != tasks.end()) tasks.erase(found);
                    Task task;
                    task.control = std::make_shared<std::atomic<Control>>(Control::Running);
                    task.worker = std::jthread([this, record = command.record, control = task.control](std::stop_token cancellation) {
                        Download(record, *control, cancellation);
                    });
                    tasks.emplace(command.record.id, std::move(task));
                }
            }
            else if (found != tasks.end() && found->second.control->load() != Control::Done)
            {
                Control expected = Control::Running;
                if (found->second.control->compare_exchange_strong(expected,
                    command.operation == ipc::TransferOp::Cancel ? Control::Cancel : Control::Pause))
                    found->second.worker.request_stop();
            }
            else if (command.operation == ipc::TransferOp::Cancel &&
                (command.record.status == DownloadStatus::Paused || command.record.status == DownloadStatus::Failed))
            {
                storage::DownloadRecord record = command.record;
                std::error_code error;
                std::filesystem::remove(Partial(record), error);
                record.status = DownloadStatus::Cancelled;
                record.downloadedBytes = 0;
                record.totalBytes.reset();
                record.winHttpValidator.clear();
                record.dateModified = Now();
                Publish(record);
            }
            mailbox.Arm();
        }
    }
    catch (...)
    {
        if (!started) ready.set_exception(std::current_exception());
        else OutputDebugStringW(L"WinHTTP worker stopped with an error.\n");
    }
    for (auto& [id, task] : tasks)
    {
        Control expected = Control::Running;
        if (task.control->compare_exchange_strong(expected, Control::Pause)) task.worker.request_stop();
    }
    tasks.clear();
}
}
