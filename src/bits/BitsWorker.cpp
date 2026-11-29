#include "BitsWorker.h"
#include "BitsJob.h"
#include <map>

namespace bits
{
Worker::Worker(std::wstring output, std::wstring scope) : output(std::move(output)), scope(std::move(scope))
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
        try
        {
            ipc::BitsCommand command;
            command.operation = ipc::BitsOp::Shutdown;
            ipc::Send(slot.c_str(), ipc::Encode(command));
        }
        catch (...) { SetEvent(stop); }
        thread.join();
    }
}
void Worker::Run(std::promise<void> ready)
{
    bool started = false;
    try
    {
        Manager manager;
        ipc::DatagramMailbox mailbox;
        mailbox.Open(slot.c_str());
        std::map<std::int32_t, Job> jobs;
        ready.set_value();
        started = true;
        HANDLE handles[] = {stop, mailbox.Event()};
        for (;;)
        {
            const DWORD wait = WaitForMultipleObjects(2, handles, FALSE, INFINITE);
            if (wait == WAIT_OBJECT_0) break;
            if (wait != WAIT_OBJECT_0 + 1) throw std::runtime_error("BITS mailbox wait");
            const ipc::BitsCommand command = ipc::DecodeBitsCommand(mailbox.Take());
            if (command.operation == ipc::BitsOp::Shutdown) break;
            try
            {
                if (command.operation == ipc::BitsOp::Create)
                {
                    Job job = Job::Create(manager, L"AtomDL " + scope + L" " + std::to_wstring(command.id),
                        command.record.url, command.record.destinationPath, command.priority);
                    jobs.insert_or_assign(command.id, std::move(job));
                }
                else
                {
                    Job& job = jobs.at(command.id);
                    switch (command.operation)
                    {
                    case ipc::BitsOp::Resume:
                    case ipc::BitsOp::Retry: job.Resume(); break;
                    case ipc::BitsOp::Suspend: job.Suspend(); break;
                    case ipc::BitsOp::Cancel: job.Cancel(); jobs.erase(command.id); break;
                    case ipc::BitsOp::Priority: job.SetPriority(command.priority); break;
                    case ipc::BitsOp::Finalize: job.Complete(); jobs.erase(command.id); break;
                    default: break;
                    }
                }
            }
            catch (const std::exception& error) { OutputDebugStringA(error.what()); }
            mailbox.Arm();
        }
    }
    catch (...)
    {
        if (!started) ready.set_exception(std::current_exception());
        else OutputDebugStringW(L"AtomDL BITS worker terminated with an error.\n");
    }
}
}
