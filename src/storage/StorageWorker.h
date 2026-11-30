#pragma once
#include "DatabasePaths.h"
#include "../ipc/StorageProtocol.h"
#include <windows.h>
#include <future>
#include <thread>

namespace storage
{
class StorageWorker final
{
public:
    explicit StorageWorker(DatabasePaths paths, std::wstring output = {}, bool useBits = false, bool useWinHttp = false);
    ~StorageWorker();
    StorageWorker(const StorageWorker&) = delete;
    StorageWorker& operator=(const StorageWorker&) = delete;
    void Stop();
    const std::wstring& Slot() const { return slot; }

private:
    void Run(const DatabasePaths& paths, std::promise<void> ready);
    std::wstring output;
    bool useBits;
    bool useWinHttp;
    std::wstring slot = ipc::StorageSlot();
    HANDLE stop = nullptr;
    std::thread thread;
};
}
