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
        SetEvent(stop);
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
            ready.set_value();
            initialized = true;
            WaitForSingleObject(stop, INFINITE);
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
