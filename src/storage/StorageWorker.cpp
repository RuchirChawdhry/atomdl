#include "StorageWorker.h"
#include "EsentDatabase.h"
#include "DownloadStore.h"
#include <stdexcept>
#include <utility>
#include <algorithm>
#include <unordered_set>

namespace storage
{
namespace
{
void Publish(DownloadStore& store, const std::wstring& output, const ipc::CatalogQuery& query)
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
    ipc::Send(output.c_str(), ipc::Encode(event));
    event.type = ipc::CatalogEventType::Record;
    for (const DownloadRecord& record : records)
    {
        event.record = record;
        ipc::Send(output.c_str(), ipc::Encode(event));
    }
    event.type = ipc::CatalogEventType::End;
    ipc::Send(output.c_str(), ipc::Encode(event));
}
}
StorageWorker::StorageWorker(DatabasePaths paths, std::wstring output) : output(std::move(output))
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
            ready.set_value();
            initialized = true;
            ipc::CatalogQuery query;
            HANDLE handles[] = {stop, mailbox.Event()};
            for (;;)
            {
                const DWORD wait = WaitForMultipleObjects(2, handles, FALSE, INFINITE);
                if (wait == WAIT_OBJECT_0)
                    break;
                if (wait != WAIT_OBJECT_0 + 1)
                    throw std::runtime_error("Storage mailbox wait");
                const ipc::StorageCommand command = ipc::DecodeCommand(mailbox.Take());
                if (command.operation == ipc::StorageOp::Shutdown)
                    break;
                try
                {
                    switch (command.operation)
                    {
                    case ipc::StorageOp::Insert: store.Insert(command.record); break;
                    case ipc::StorageOp::Update: store.Update(command.record); break;
                    case ipc::StorageOp::Delete: store.Delete(command.id); break;
                    case ipc::StorageOp::Query: query = command.query; break;
                    default: break;
                    }
                    if (!output.empty())
                        Publish(store, output, query);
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
                    ipc::Send(output.c_str(), ipc::Encode(event));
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
