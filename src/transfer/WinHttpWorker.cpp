#include "WinHttpWorker.h"
#include "Transfer.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>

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
    ipc::Send(output.c_str(), ipc::Encode(event));
}
void WinHttpWorker::Download(storage::DownloadRecord record, std::atomic<Control>& control)
{
    const std::filesystem::path part = Partial(record);
    record.downloadedBytes = 0;
    record.totalBytes.reset();
    record.status = DownloadStatus::Downloading;
    record.errorCode.reset();
    record.dateModified = Now();
    try
    {
        // Initial implementation restarts an interrupted request instead of mixing
        // bytes from potentially different representations. Range recovery is separate.
        std::ofstream file(part, std::ios::binary | std::ios::trunc);
        if (!file) throw std::runtime_error("Open WinHTTP partial file");
        Request request;
        request.url = record.url;
        request.noProxy = record.url.starts_with(L"http://127.0.0.1:");
        request.timeoutMs = 5000;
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
        });
        file.close();
        if (!file) throw std::runtime_error("Close WinHTTP partial file");
        if (response.status != 200) throw std::runtime_error("HTTP response is not 200 OK");
        if (control.load() != Control::Running) throw Interrupted{};
        if (!MoveFileExW(part.c_str(), record.destinationPath.c_str(), MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Finalize WinHTTP download");
        record.totalBytes = record.downloadedBytes;
        record.status = DownloadStatus::Completed;
        record.dateCompleted = Now();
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
    if (record.status == DownloadStatus::Cancelled)
    {
        std::error_code error;
        std::filesystem::remove(part, error);
        record.downloadedBytes = 0;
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
        ready.set_value();
        started = true;
        HANDLE events[] = {stop, mailbox.Event()};
        for (;;)
        {
            const DWORD wait = WaitForMultipleObjects(2, events, FALSE, INFINITE);
            if (wait == WAIT_OBJECT_0) break;
            if (wait != WAIT_OBJECT_0 + 1) throw std::runtime_error("WinHTTP mailbox wait");
            const ipc::TransferCommand command = ipc::DecodeTransferCommand(mailbox.Take());
            const auto found = tasks.find(command.record.id);
            if (command.operation == ipc::TransferOp::Start)
            {
                if (found == tasks.end() || found->second.control->load() == Control::Done)
                {
                    if (found != tasks.end()) tasks.erase(found);
                    Task task;
                    task.control = std::make_shared<std::atomic<Control>>(Control::Running);
                    task.worker = std::jthread([this, record = command.record, control = task.control] {
                        Download(record, *control);
                    });
                    tasks.emplace(command.record.id, std::move(task));
                }
            }
            else if (found != tasks.end() && found->second.control->load() != Control::Done)
            {
                found->second.control->store(command.operation == ipc::TransferOp::Cancel ? Control::Cancel : Control::Pause);
            }
            else if (command.operation == ipc::TransferOp::Cancel &&
                (command.record.status == DownloadStatus::Paused || command.record.status == DownloadStatus::Failed))
            {
                storage::DownloadRecord record = command.record;
                std::error_code error;
                std::filesystem::remove(Partial(record), error);
                record.status = DownloadStatus::Cancelled;
                record.downloadedBytes = 0;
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
        task.control->compare_exchange_strong(expected, Control::Pause);
    }
    tasks.clear();
}
}
