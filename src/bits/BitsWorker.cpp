#include "BitsWorker.h"

namespace bits
{
Worker::Worker()
{
    stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stop) throw std::runtime_error("Create BITS stop event");
    std::promise<void> ready;
    std::future<void> started = ready.get_future();
    try
    {
        thread = std::thread(&Worker::Run, this, std::move(ready));
        started.get();
    }
    catch (...)
    {
        Stop();
        CloseHandle(stop);
        throw;
    }
}
Worker::~Worker()
{
    Stop();
    CloseHandle(stop);
}
void Worker::Stop()
{
    if (thread.joinable())
    {
        SetEvent(stop);
        thread.join();
    }
}
void Worker::Run(std::promise<void> ready)
{
    bool started = false;
    try
    {
        Manager manager;
        ready.set_value();
        started = true;
        WaitForSingleObject(stop, INFINITE);
    }
    catch (...)
    {
        if (!started) ready.set_exception(std::current_exception());
        else OutputDebugStringW(L"AtomDL BITS worker terminated with an error.\n");
    }
}
}
