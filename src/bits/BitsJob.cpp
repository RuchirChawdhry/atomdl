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

Job Job::Get(Manager& manager, const GUID& id)
{
    Microsoft::WRL::ComPtr<IBackgroundCopyJob> job;
    GUID key = id;
    Check(manager.Native()->GetJob(key, job.GetAddressOf()), "GetJob");
    return Job(std::move(job));
}
std::vector<Job> Job::Enumerate(Manager& manager)
{
    Microsoft::WRL::ComPtr<IEnumBackgroundCopyJobs> cursor;
    Check(manager.Native()->EnumJobs(0, cursor.GetAddressOf()), "EnumJobs");
    std::vector<Job> jobs;
    for (;;)
    {
        Microsoft::WRL::ComPtr<IBackgroundCopyJob> value;
        ULONG fetched = 0;
        Check(cursor->Next(1, value.GetAddressOf(), &fetched), "Next job");
        if (!fetched) break;
        jobs.push_back(Job(std::move(value)));
    }
    return jobs;
}
std::wstring Job::Name() const
{
    LPWSTR name = nullptr;
    Check(job->GetDisplayName(&name), "GetDisplayName");
    const std::wstring result(name);
    CoTaskMemFree(name);
    return result;
}
std::vector<Job::File> Job::Files() const
{
    Microsoft::WRL::ComPtr<IEnumBackgroundCopyFiles> cursor;
    Check(job->EnumFiles(cursor.GetAddressOf()), "EnumFiles");
    std::vector<File> files;
    for (;;)
    {
        Microsoft::WRL::ComPtr<IBackgroundCopyFile> value;
        ULONG fetched = 0;
        Check(cursor->Next(1, value.GetAddressOf(), &fetched), "Next file");
        if (!fetched) break;
        LPWSTR name = nullptr;
        File file;
        Check(value->GetRemoteName(&name), "GetRemoteName");
        file.remote = name;
        CoTaskMemFree(name);
        Check(value->GetLocalName(&name), "GetLocalName");
        file.local = name;
        CoTaskMemFree(name);
        Check(value->GetProgress(&file.progress), "GetFileProgress");
        files.push_back(std::move(file));
    }
    return files;
}

Job::Metadata Job::Inspect() const
{
    Metadata value;
    value.state = State();
    Check(job->GetProgress(&value.progress), "GetProgress");
    Check(job->GetTimes(&value.times), "GetTimes");
    Check(job->GetPriority(&value.priority), "GetPriority");
    Check(job->GetErrorCount(&value.errorCount), "GetErrorCount");
    if (value.state == BG_JOB_STATE_ERROR || value.state == BG_JOB_STATE_TRANSIENT_ERROR)
    {
        Microsoft::WRL::ComPtr<IBackgroundCopyError> error;
        Check(job->GetError(error.GetAddressOf()), "GetError");
        Check(error->GetError(&value.errorContext, &value.error), "Get native error");
        LPWSTR description = nullptr;
        if (SUCCEEDED(error->GetErrorDescription(GetUserDefaultUILanguage(), &description)))
        {
            value.errorDescription = description;
            CoTaskMemFree(description);
        }
    }
    return value;
}
}
