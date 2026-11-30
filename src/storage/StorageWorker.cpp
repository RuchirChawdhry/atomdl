#include "StorageWorker.h"
#include "EsentDatabase.h"
#include "DownloadStore.h"
#include "../ipc/BitsProtocol.h"
#include "../ipc/TransferProtocol.h"
#include <bitsmsg.h>
#include <stdexcept>
#include <utility>
#include <algorithm>
#include <unordered_set>

namespace storage
{
namespace
{
std::int64_t Now()
{
    FILETIME time{};
    GetSystemTimeAsFileTime(&time);
    ULARGE_INTEGER value{};
    value.LowPart = time.dwLowDateTime;
    value.HighPart = time.dwHighDateTime;
    return static_cast<std::int64_t>(value.QuadPart);
}
void SendBits(ipc::BitsOp operation, const DownloadRecord& record,
              BG_JOB_PRIORITY priority = BG_JOB_PRIORITY_FOREGROUND)
{
    ipc::BitsCommand command;
    command.operation = operation;
    command.id = record.id;
    command.job = record.bitsJobId.value_or(GUID{});
    command.priority = priority;
    command.record = record;
    ipc::Send(ipc::BitsSlot().c_str(), ipc::Encode(command));
}
void StartBits(DownloadStore& store, const DownloadRecord& request)
{
    DownloadRecord record = store.Get(request.id).value();
    if (record.bitsJobId && record.status != DownloadStatus::Cancelled)
    {
        SendBits(ipc::BitsOp::Resume, record);
        return;
    }
    if (record.status == DownloadStatus::Completed || record.status == DownloadStatus::Downloading)
        throw std::runtime_error("Download already started or completed");
    if (request.destinationPath.empty() || !std::filesystem::path(request.destinationPath).is_absolute())
        throw std::runtime_error("Select an absolute destination path");
    if (std::filesystem::exists(request.destinationPath))
        throw std::runtime_error("Destination already exists");
    for (const DownloadRecord& item : store.Enumerate())
        if (item.id != record.id && !item.destinationPath.empty() &&
            _wcsicmp(item.destinationPath.c_str(), request.destinationPath.c_str()) == 0)
            throw std::runtime_error("Destination belongs to another catalog entry");
    record.bitsJobId.reset();
    record.bitsState.reset();
    record.bitsErrorCount.reset();
    record.bitsErrorContext.reset();
    record.dateCompleted.reset();
    record.destinationPath = request.destinationPath;
    record.status = DownloadStatus::Queued;
    record.dateStarted = Now();
    record.dateModified = *record.dateStarted;
    record.downloadedBytes = 0;
    record.totalBytes.reset();
    record.errorCode.reset();
    store.Update(record);
    SendBits(ipc::BitsOp::Create, record);
}
void SendWinHttp(ipc::TransferOp operation, const DownloadRecord& record)
{
    ipc::TransferCommand command;
    command.operation = operation;
    command.record = record;
    ipc::Send(ipc::WinHttpSlot().c_str(), ipc::Encode(command));
}
void StartWinHttp(DownloadStore& store, const DownloadRecord& request)
{
    DownloadRecord record = store.Get(request.id).value();
    if (record.status == DownloadStatus::Completed || record.status == DownloadStatus::Downloading)
        throw std::runtime_error("Download already started or completed");
    if (request.destinationPath.empty() || !std::filesystem::path(request.destinationPath).is_absolute())
        throw std::runtime_error("Select an absolute destination path");
    if (std::filesystem::exists(request.destinationPath))
        throw std::runtime_error("Destination already exists");
    for (const DownloadRecord& item : store.Enumerate())
        if (item.id != record.id && !item.destinationPath.empty() &&
            _wcsicmp(item.destinationPath.c_str(), request.destinationPath.c_str()) == 0)
            throw std::runtime_error("Destination belongs to another catalog entry");
    if (record.destinationPath != request.destinationPath || record.status == DownloadStatus::Cancelled)
    {
        record.downloadedBytes = 0;
        record.totalBytes.reset();
        record.winHttpValidator.clear();
    }
    record.destinationPath = request.destinationPath;
    record.status = DownloadStatus::Downloading;
    record.dateStarted = Now();
    record.dateModified = *record.dateStarted;
    record.dateCompleted.reset();
    record.errorCode.reset();
    store.Update(record);
    SendWinHttp(ipc::TransferOp::Start, record);
}
void ApplyBits(DownloadStore& store, const ipc::BitsEvent& event)
{
    const std::optional<DownloadRecord> existing = store.Get(event.id);
    if (!existing) return;
    DownloadRecord record = *existing;
    if (record.bitsJobId && !IsEqualGUID(*record.bitsJobId, event.job) &&
        !IsEqualGUID(event.job, GUID{})) return;
    if (event.type == ipc::BitsEventType::Missing)
    {
        // A transferred job may have been finalized before the catalog commit.
        // Only accept an existing destination with the exact recorded size in that state.
        const bool finalized = record.bitsState == BG_JOB_STATE_TRANSFERRED && record.totalBytes &&
            std::filesystem::is_regular_file(record.destinationPath) &&
            std::filesystem::file_size(record.destinationPath) == static_cast<std::uint64_t>(*record.totalBytes);
        record.status = finalized ? DownloadStatus::Completed : DownloadStatus::Failed;
        if (finalized)
        {
            record.bitsState = BG_JOB_STATE_ACKNOWLEDGED;
            record.dateCompleted = Now();
            record.errorCode.reset();
        }
        else
        {
            record.bitsJobId.reset();
            record.bitsState.reset();
            record.errorCode = static_cast<std::int32_t>(event.error);
        }
        record.dateModified = Now();
        store.Update(record);
        return;
    }
    if (event.type == ipc::BitsEventType::Error)
    {
        record.errorCode = static_cast<std::int32_t>(event.error);
        if (!record.bitsJobId) record.status = DownloadStatus::Failed;
        record.dateModified = Now();
        store.Update(record);
        return;
    }
    if (event.type == ipc::BitsEventType::Associated)
        record.bitsJobId = event.job;
    if (!record.bitsJobId) return;
    const auto previous = record.bitsState;
    const DownloadStatus previousStatus = record.status;
    record.bitsState = static_cast<std::int32_t>(event.state);
    record.bitsPriority = static_cast<std::uint8_t>(event.priority);
    record.bitsErrorContext = static_cast<std::int32_t>(event.context);
    record.bitsErrorCount = static_cast<std::int32_t>(event.errorCount);
    record.errorCode = FAILED(event.error) ? std::optional<std::int32_t>(event.error) : std::nullopt;
    record.downloadedBytes = static_cast<std::int64_t>(event.transferred);
    record.totalBytes = event.total == BG_SIZE_UNKNOWN ? std::nullopt :
        std::optional<std::int64_t>(static_cast<std::int64_t>(event.total));
    switch (event.state)
    {
    case BG_JOB_STATE_QUEUED:
    case BG_JOB_STATE_CONNECTING:
    case BG_JOB_STATE_TRANSIENT_ERROR: record.status = DownloadStatus::Queued; break;
    case BG_JOB_STATE_TRANSFERRING:
    case BG_JOB_STATE_TRANSFERRED: record.status = DownloadStatus::Downloading; break;
    case BG_JOB_STATE_SUSPENDED: record.status = DownloadStatus::Paused; break;
    case BG_JOB_STATE_ERROR: record.status = DownloadStatus::Failed; break;
    case BG_JOB_STATE_ACKNOWLEDGED:
        record.status = DownloadStatus::Completed;
        record.dateCompleted = Now();
        break;
    case BG_JOB_STATE_CANCELLED: record.status = DownloadStatus::Cancelled; break;
    }
    if (event.type == ipc::BitsEventType::Associated ||
        (event.type == ipc::BitsEventType::Reconnected && event.state == BG_JOB_STATE_SUSPENDED &&
         previousStatus == DownloadStatus::Queued)) record.status = DownloadStatus::Queued;
    if (record != *existing)
    {
        record.dateModified = Now();
        store.Update(record);
    }
    // Resume only after the suspended job's GUID is durably committed.
    if (event.type == ipc::BitsEventType::Associated ||
        (event.type == ipc::BitsEventType::Reconnected && event.state == BG_JOB_STATE_SUSPENDED &&
         previousStatus == DownloadStatus::Queued))
        SendBits(ipc::BitsOp::Resume, record);
    else if (event.state == BG_JOB_STATE_TRANSFERRED && (previous != BG_JOB_STATE_TRANSFERRED || event.type == ipc::BitsEventType::Reconnected))
        SendBits(ipc::BitsOp::Finalize, record);
}

void Publish(DownloadStore& store, const ipc::DatagramSender& sender, const ipc::CatalogQuery& query)
{
    const std::vector<DownloadRecord> all = store.Enumerate();
    std::vector<DownloadRecord> records = query.status
        ? store.ByStatus(static_cast<DownloadStatus>(query.status)) : all;
    if (query.order != ipc::CatalogOrder::Primary)
    {
        DownloadOrder order = DownloadOrder::DateAdded;
        switch (query.order)
        {
        case ipc::CatalogOrder::TotalBytes: order = DownloadOrder::TotalBytes; break;
        case ipc::CatalogOrder::DownloadedBytes: order = DownloadOrder::DownloadedBytes; break;
        default: break;
        }
        std::vector<DownloadRecord> ordered = store.Ordered(order, query.descending);
        if (query.status)
        {
            std::unordered_set<std::int32_t> matching;
            for (const DownloadRecord& record : records)
                matching.insert(record.id);
            std::erase_if(ordered, [&matching](const DownloadRecord& record)
                { return !matching.contains(record.id); });
        }
        records = std::move(ordered);
    }
    ipc::CatalogEvent event;
    event.query = query;
    event.total = static_cast<std::uint32_t>(all.size());
    event.active = static_cast<std::uint32_t>(std::count_if(all.begin(), all.end(),
        [](const DownloadRecord& record) { return record.status == DownloadStatus::Downloading; }));
    sender.Write(ipc::Encode(event));
    event.type = ipc::CatalogEventType::Record;
    for (const DownloadRecord& record : records)
    {
        event.record = record;
        sender.Write(ipc::Encode(event));
    }
    event.type = ipc::CatalogEventType::End;
    sender.Write(ipc::Encode(event));
}
}
StorageWorker::StorageWorker(DatabasePaths paths, std::wstring output, bool useBits, bool useWinHttp) : output(std::move(output)), useBits(useBits), useWinHttp(useWinHttp)
{
    stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stop)
        throw std::runtime_error("Create storage stop event");
    std::promise<void> ready;
    std::future<void> started = ready.get_future();
    try
    {
        thread = std::thread(&StorageWorker::Run, this, std::move(paths), std::move(ready));
        started.get();
    }
    catch (...)
    {
        Stop();
        CloseHandle(stop);
        throw;
    }
}

StorageWorker::~StorageWorker()
{
    Stop();
    CloseHandle(stop);
}

void StorageWorker::Stop()
{
    if (thread.joinable())
    {
        try
        {
            ipc::StorageCommand command;
            command.operation = ipc::StorageOp::Shutdown;
            ipc::Send(slot.c_str(), ipc::Encode(command));
        }
        catch (...)
        {
            SetEvent(stop);
        }
        thread.join();
    }
}

void StorageWorker::Run(const DatabasePaths& paths, std::promise<void> ready)
{
    bool initialized = false;
    try
    {
        EsentDatabase database(paths);
        {
            DownloadStore store(database);
            ipc::DatagramMailbox mailbox;
            mailbox.Open(slot.c_str());
            std::optional<ipc::DatagramSender> catalogSender;
            if (!output.empty()) catalogSender.emplace(output.c_str());
            ipc::DatagramMailbox bitsEvents;
            if (useBits) bitsEvents.Open(ipc::BitsEventsSlot().c_str());
            ipc::DatagramMailbox winHttpEvents;
            if (useWinHttp) winHttpEvents.Open(ipc::WinHttpEventsSlot().c_str());
            ready.set_value();
            initialized = true;
            ipc::CatalogQuery query;
            HANDLE handles[] = {stop, mailbox.Event(), nullptr, nullptr};
            DWORD count = 2;
            DWORD bitsIndex = MAXDWORD, winHttpIndex = MAXDWORD;
            if (useBits) { bitsIndex = count; handles[count++] = bitsEvents.Event(); }
            if (useWinHttp) { winHttpIndex = count; handles[count++] = winHttpEvents.Event(); }
            for (;;)
            {
                const DWORD wait = WaitForMultipleObjects(count, handles, FALSE, INFINITE);
                if (wait == WAIT_OBJECT_0)
                    break;
                if (useWinHttp && wait == WAIT_OBJECT_0 + winHttpIndex)
                {
                    try
                    {
                        const ipc::CatalogEvent event = ipc::DecodeEvent(winHttpEvents.TakeView());
                        const auto existing = store.Get(event.record.id);
                        if (existing && existing->engine == transfer::Engine::WinHttp)
                        {
                            store.Update(event.record);
                            if (!output.empty())
                            {
                                const bool stableOrder = existing->status == event.record.status &&
                                    (query.order != ipc::CatalogOrder::TotalBytes || existing->totalBytes == event.record.totalBytes) &&
                                    (query.order != ipc::CatalogOrder::DownloadedBytes || existing->downloadedBytes == event.record.downloadedBytes);
                                if (stableOrder)
                                {
                                    if (!query.status || query.status == static_cast<std::uint8_t>(event.record.status))
                                    {
                                        ipc::CatalogEvent changed = event;
                                        changed.query = query;
                                        catalogSender->Write(ipc::Encode(changed));
                                    }
                                }
                                else Publish(store, *catalogSender, query);
                            }
                        }
                    }
                    catch (const std::exception& error) { OutputDebugStringA(error.what()); }
                    winHttpEvents.Arm();
                    continue;
                }
                if (useBits && wait == WAIT_OBJECT_0 + bitsIndex)
                {
                    try
                    {
                        const ipc::BitsEvent event = ipc::DecodeBitsEvent(bitsEvents.TakeView());
                        if (event.type == ipc::BitsEventType::Properties)
                        {
                            if (!output.empty())
                            {
                                ipc::CatalogEvent details;
                                details.type = ipc::CatalogEventType::Properties;
                                details.error = event.details;
                                catalogSender->Write(ipc::Encode(details));
                            }
                            bitsEvents.Arm();
                            continue;
                        }
                        const auto before = store.Get(event.id);
                        ApplyBits(store, event);
                        const auto after = store.Get(event.id);
                        if (!output.empty() && before != after)
                        {
                            const bool stableOrder = before && after &&
                                (query.order != ipc::CatalogOrder::TotalBytes || before->totalBytes == after->totalBytes) &&
                                (query.order != ipc::CatalogOrder::DownloadedBytes || before->downloadedBytes == after->downloadedBytes);
                            if (stableOrder && before->status == after->status)
                            {
                                if (query.status == 0 || query.status == static_cast<std::uint8_t>(after->status))
                                {
                                    ipc::CatalogEvent changed;
                                    changed.type = ipc::CatalogEventType::Changed;
                                    changed.query = query;
                                    changed.record = *after;
                                    catalogSender->Write(ipc::Encode(changed));
                                }
                            }
                            else
                                Publish(store, *catalogSender, query);
                        }
                    }
                    catch (const std::exception& error) { OutputDebugStringA(error.what()); }
                    bitsEvents.Arm();
                    continue;
                }
                if (wait != WAIT_OBJECT_0 + 1)
                    throw std::runtime_error("Storage mailbox wait");
                const ipc::StorageCommand command = ipc::DecodeCommand(mailbox.TakeView());
                if (command.operation == ipc::StorageOp::Shutdown)
                    break;
                try
                {
                    switch (command.operation)
                    {
                    case ipc::StorageOp::Insert: store.Insert(command.record); break;
                    case ipc::StorageOp::Update: store.Update(command.record); break;
                    case ipc::StorageOp::Delete:
                    {
                        const auto record = store.Get(command.id);
                        if (useBits && record && record->bitsJobId &&
                            record->status != DownloadStatus::Completed && record->status != DownloadStatus::Cancelled)
                            throw std::runtime_error("Cancel the active BITS job before removing the catalog entry");
                        if (useWinHttp && record && record->engine == transfer::Engine::WinHttp &&
                            record->dateStarted && record->status != DownloadStatus::Completed &&
                            record->status != DownloadStatus::Cancelled)
                            throw std::runtime_error("Cancel the WinHTTP download before removing the catalog entry");
                        store.Delete(command.id);
                        break;
                    }
                    case ipc::StorageOp::Query: query = command.query; break;
                    case ipc::StorageOp::ReconcileBits:
                        for (DownloadRecord record : store.Enumerate())
                        {
                            if (record.engine == transfer::Engine::WinHttp)
                            {
                                if (useWinHttp && record.status == DownloadStatus::Downloading)
                                {
                                    record.status = DownloadStatus::Paused;
                                    record.dateModified = Now();
                                    store.Update(record);
                                }
                                continue;
                            }
                            if (useBits && (record.bitsJobId || (record.dateStarted && !record.destinationPath.empty())) &&
                                record.status != DownloadStatus::Completed && record.status != DownloadStatus::Cancelled)
                                SendBits(ipc::BitsOp::Reconnect, record);
                        }
                        break;
                    case ipc::StorageOp::StartBits:
                    {
                        const DownloadRecord record = store.Get(command.record.id).value();
                        if (record.engine == transfer::Engine::WinHttp)
                        {
                            if (useWinHttp) StartWinHttp(store, command.record);
                        }
                        else if (useBits) StartBits(store, command.record);
                        break;
                    }
                    case ipc::StorageOp::ResumeBits:
                    case ipc::StorageOp::RetryBits:
                    case ipc::StorageOp::SuspendBits:
                    case ipc::StorageOp::CancelBits:
                    case ipc::StorageOp::InspectBits:
                    case ipc::StorageOp::PriorityBits:
                    {
                        const DownloadRecord record = store.Get(command.id).value();
                        if (record.engine == transfer::Engine::WinHttp)
                        {
                            if (!useWinHttp) break;
                            if (command.operation == ipc::StorageOp::ResumeBits || command.operation == ipc::StorageOp::RetryBits)
                                StartWinHttp(store, record);
                            else if (command.operation == ipc::StorageOp::SuspendBits)
                                SendWinHttp(ipc::TransferOp::Pause, record);
                            else if (command.operation == ipc::StorageOp::CancelBits)
                                SendWinHttp(ipc::TransferOp::Cancel, record);
                            break;
                        }
                        if (!useBits) break;
                        if (command.operation == ipc::StorageOp::RetryBits &&
                            (!record.bitsJobId || record.status == DownloadStatus::Cancelled))
                        {
                            StartBits(store, record);
                            break;
                        }
                        ipc::BitsOp operation = ipc::BitsOp::Resume;
                        if (command.operation == ipc::StorageOp::SuspendBits) operation = ipc::BitsOp::Suspend;
                        if (command.operation == ipc::StorageOp::CancelBits) operation = ipc::BitsOp::Cancel;
                        if (command.operation == ipc::StorageOp::RetryBits) operation = ipc::BitsOp::Retry;
                        if (command.operation == ipc::StorageOp::InspectBits) operation = ipc::BitsOp::Inspect;
                        if (command.operation == ipc::StorageOp::PriorityBits) operation = ipc::BitsOp::Priority;
                        SendBits(operation, record, static_cast<BG_JOB_PRIORITY>(command.priority));
                        break;
                    }
                    default: break;
                    }
                    if (!output.empty())
                        Publish(store, *catalogSender, query);
                }
                catch (const std::exception& error)
                {
                    if (output.empty())
                        throw;
                    const std::string detail(error.what());
                    ipc::CatalogEvent event;
                    event.type = ipc::CatalogEventType::Error;
                    event.query = query;
                    event.error.assign(detail.begin(), detail.end());
                    catalogSender->Write(ipc::Encode(event));
                }
                mailbox.Arm();
            }
        }
        database.Close();
    }
    catch (...)
    {
        if (!initialized)
            ready.set_exception(std::current_exception());
        else
            OutputDebugStringW(L"AtomDL storage worker terminated with an error.\n");
    }
}
}
