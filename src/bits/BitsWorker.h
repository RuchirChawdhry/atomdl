#pragma once
#include "BitsManager.h"
#include "../ipc/BitsProtocol.h"
#include <thread>
#include <future>
#include <filesystem>

namespace bits
{
std::wstring CatalogScope(const std::filesystem::path& root);
class Worker final
{
public:
    explicit Worker(std::wstring output = {}, std::wstring scope = L"test");
    ~Worker();
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;
    void Stop();
    const std::wstring& Slot() const { return slot; }
private:
    void Run(std::promise<void> ready);
    std::wstring slot = ipc::BitsSlot();
    std::wstring output;
    std::wstring scope;
    HANDLE stop = nullptr;
    std::thread thread;
};
}
