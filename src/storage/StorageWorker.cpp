#include "StorageWorker.h"
#include "EsentDatabase.h"
#include "DownloadStore.h"
#include <stdexcept>
#include <utility>

namespace storage
{
StorageWorker::StorageWorker(DatabasePaths paths)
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
                switch (command.operation)
                {
                case ipc::StorageOp::Insert: store.Insert(command.record); break;
                case ipc::StorageOp::Update: store.Update(command.record); break;
                case ipc::StorageOp::Delete: store.Delete(command.id); break;
                case ipc::StorageOp::Query:
                    if (command.query.status)
                        store.ByStatus(static_cast<DownloadStatus>(command.query.status));
                    else
                        store.Enumerate();
                    break;
                default: break;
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
