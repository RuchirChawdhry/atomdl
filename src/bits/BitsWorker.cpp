#include "BitsWorker.h"
#include "BitsJob.h"
#include "BitsCallback.h"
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
        Microsoft::WRL::ComPtr<Callback> callback;
        callback.Attach(new Callback([name = slot](const GUID& id, Notification) {
            ipc::BitsCommand command;
            command.operation = ipc::BitsOp::Notify;
            command.job = id;
            ipc::Send(name.c_str(), ipc::Encode(command));
        }));
        const auto publish = [this](std::int32_t id, Job& job, ipc::BitsEventType type)
        {
            const Job::Metadata metadata = job.Inspect();
            ipc::BitsEvent event;
            event.type = type;
            event.id = id;
            event.job = job.Id();
            event.state = metadata.state;
            event.priority = metadata.priority;
            event.total = metadata.progress.BytesTotal;
            event.transferred = metadata.progress.BytesTransferred;
            event.error = metadata.error;
            event.context = metadata.errorContext;
            event.errorCount = metadata.errorCount;
            if (!output.empty()) ipc::Send(output.c_str(), ipc::Encode(event));
        };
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
                    if (jobs.contains(command.id)) throw std::runtime_error("BITS record already owns a job");
                    Job job = Job::Create(manager, L"AtomDL " + scope + L" " + std::to_wstring(command.id),
                        command.record.url, command.record.destinationPath, command.priority,
                        command.record.url.starts_with(L"http://127.0.0.1:"));
                    Job& active = jobs.insert_or_assign(command.id, std::move(job)).first->second;
                    Register(active, callback.Get());
                    publish(command.id, active, ipc::BitsEventType::Associated);
                }
                else if (command.operation == ipc::BitsOp::Notify)
                {
                    for (auto& [id, job] : jobs)
                        if (IsEqualGUID(job.Id(), command.job))
                        {
                            publish(id, job, ipc::BitsEventType::State);
                            break;
                        }
                }
                else
                {
                    Job& job = jobs.at(command.id);
                    switch (command.operation)
                    {
                    case ipc::BitsOp::Resume:
                    case ipc::BitsOp::Retry: job.Resume(); break;
                    case ipc::BitsOp::Suspend: job.Suspend(); break;
                    case ipc::BitsOp::Cancel:
                    case ipc::BitsOp::Finalize:
                    {
                        ipc::BitsEvent event;
                        event.id = command.id;
                        event.job = job.Id();
                        const Job::Metadata metadata = job.Inspect();
                        event.total = metadata.progress.BytesTotal;
                        event.transferred = metadata.progress.BytesTransferred;
                        event.priority = metadata.priority;
                        if (command.operation == ipc::BitsOp::Cancel)
                        {
                            job.Cancel();
                            event.state = BG_JOB_STATE_CANCELLED;
                        }
                        else
                        {
                            job.Complete();
                            event.state = BG_JOB_STATE_ACKNOWLEDGED;
                        }
                        jobs.erase(command.id);
                        if (!output.empty()) ipc::Send(output.c_str(), ipc::Encode(event));
                        break;
                    }
                    case ipc::BitsOp::Priority: job.SetPriority(command.priority); break;
                    default: break;
                    }
                    if (jobs.contains(command.id)) publish(command.id, jobs.at(command.id), ipc::BitsEventType::State);
                }
            }
            catch (const std::exception& error)
            {
                OutputDebugStringA(error.what());
                ipc::BitsEvent event;
                event.type = ipc::BitsEventType::Error;
                event.id = command.id;
                event.job = command.job;
                event.error = E_FAIL;
                if (!output.empty()) ipc::Send(output.c_str(), ipc::Encode(event));
            }
            mailbox.Arm();
        }
        for (auto& [id, job] : jobs) job.Native()->SetNotifyInterface(nullptr);
    }
    catch (...)
    {
        if (!started) ready.set_exception(std::current_exception());
        else OutputDebugStringW(L"AtomDL BITS worker terminated with an error.\n");
    }
}
}
