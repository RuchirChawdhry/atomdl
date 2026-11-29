#pragma once
#include "DatabasePaths.h"
#include <windows.h>
#include <future>
#include <thread>

namespace storage
{
class StorageWorker final
{
public:
    explicit StorageWorker(DatabasePaths paths);
    ~StorageWorker();
    StorageWorker(const StorageWorker&) = delete;
    StorageWorker& operator=(const StorageWorker&) = delete;
    void Stop();

private:
    void Run(const DatabasePaths& paths, std::promise<void> ready);
    HANDLE stop = nullptr;
    std::thread thread;
};
}
