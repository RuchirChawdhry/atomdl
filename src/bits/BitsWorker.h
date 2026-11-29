#pragma once
#include "BitsManager.h"
#include <thread>
#include <future>

namespace bits
{
class Worker final
{
public:
    Worker();
    ~Worker();
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;
    void Stop();
private:
    void Run(std::promise<void> ready);
    HANDLE stop = nullptr;
    std::thread thread;
};
}
