#include "BitsJob.h"
#include <utility>

namespace bits
{
Job Job::Create(Manager& manager, const std::wstring& name,
                const std::wstring& url, const std::filesystem::path& destination,
                BG_JOB_PRIORITY priority, bool noProxy)
{
    GUID id{};
    Microsoft::WRL::ComPtr<IBackgroundCopyJob> job;
    Check(manager.Native()->CreateJob(name.c_str(), BG_JOB_TYPE_DOWNLOAD,
                                      &id, job.GetAddressOf()), "CreateJob");
    try
    {
        Check(job->AddFile(url.c_str(), destination.c_str()), "AddFile");
        Check(job->SetPriority(priority), "SetPriority");
        if (noProxy)
            Check(job->SetProxySettings(BG_JOB_PROXY_USAGE_NO_PROXY, nullptr, nullptr), "SetProxySettings");
    }
    catch (...)
    {
        job->Cancel();
        throw;
    }
    return Job(std::move(job));
}

void Job::Resume() { Check(job->Resume(), "Resume"); }
void Job::Suspend() { Check(job->Suspend(), "Suspend"); }
void Job::Cancel() { Check(job->Cancel(), "Cancel"); }
void Job::Complete()
{
    if (State() != BG_JOB_STATE_TRANSFERRED)
        throw std::runtime_error("BITS job is not transferred");
    const HRESULT result = job->Complete();
    Check(result, "Complete");
    if (result != S_OK)
        throw std::runtime_error("BITS Complete did not finalize every file: " + std::to_string(result));
}
void Job::SetPriority(BG_JOB_PRIORITY priority) { Check(job->SetPriority(priority), "SetPriority"); }
GUID Job::Id() const
{
    GUID id{};
    Check(job->GetId(&id), "GetId");
    return id;
}
BG_JOB_STATE Job::State() const
{
    BG_JOB_STATE state{};
    Check(job->GetState(&state), "GetState");
    return state;
}
}
