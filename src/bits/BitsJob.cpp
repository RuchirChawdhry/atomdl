#include "BitsJob.h"
#include <bits5_0.h>
#include <sstream>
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

std::wstring Job::Details() const
{
    const Metadata metadata = Inspect();
    wchar_t guid[40]{};
    StringFromGUID2(Id(), guid, 40);
    ULONG delay = 0, timeout = 0;
    Check(job->GetMinimumRetryDelay(&delay), "GetMinimumRetryDelay");
    Check(job->GetNoProgressTimeout(&timeout), "GetNoProgressTimeout");
    LPWSTR owner = nullptr;
    Check(job->GetOwner(&owner), "GetOwner");
    std::wostringstream text;
    text << L"Job GUID: " << guid << L"\r\nOwner SID: " << owner
        << L"\r\nNative state: " << metadata.state << L"\r\nPriority: " << metadata.priority
        << L"\r\nBytes transferred: " << metadata.progress.BytesTransferred
        << L"\r\nTotal bytes: ";
    CoTaskMemFree(owner);
    if (metadata.progress.BytesTotal == BG_SIZE_UNKNOWN) text << L"Unknown";
    else text << metadata.progress.BytesTotal;
    text << L"\r\nMinimum retry delay: " << delay << L" seconds"
         << L"\r\nNo-progress timeout: " << timeout << L" seconds"
         << L"\r\nError count: " << metadata.errorCount << L"\r\nHRESULT: 0x"
         << std::hex << static_cast<unsigned long>(metadata.error) << std::dec
         << L"\r\nError context: " << metadata.errorContext << L"\r\n" << metadata.errorDescription;
    const auto timestamp = [&text](const wchar_t* label, const FILETIME& time) {
        SYSTEMTIME value{};
        if ((time.dwLowDateTime || time.dwHighDateTime) && FileTimeToSystemTime(&time, &value))
            text << L"\r\n" << label << L": " << value.wYear << L"-" << value.wMonth << L"-" << value.wDay
                 << L" " << value.wHour << L":" << value.wMinute << L":" << value.wSecond << L" UTC";
    };
    timestamp(L"Created", metadata.times.CreationTime);
    timestamp(L"Modified", metadata.times.ModificationTime);
    timestamp(L"Transferred", metadata.times.TransferCompletionTime);
    Microsoft::WRL::ComPtr<IEnumBackgroundCopyFiles> files;
    Check(job->EnumFiles(files.GetAddressOf()), "EnumFiles");
    Microsoft::WRL::ComPtr<IBackgroundCopyFile> file;
    ULONG fetched = 0;
    if (SUCCEEDED(files->Next(1, file.GetAddressOf(), &fetched)) && fetched)
    {
        Microsoft::WRL::ComPtr<IBackgroundCopyFile5> extended;
        if (SUCCEEDED(file.As(&extended)))
        {
            BITS_FILE_PROPERTY_VALUE headers{};
            if (SUCCEEDED(extended->GetProperty(BITS_FILE_PROPERTY_ID_HTTP_RESPONSE_HEADERS, &headers)) && headers.String)
            {
                text << L"\r\n\r\nHTTP response headers:\r\n" << headers.String;
                CoTaskMemFree(headers.String);
            }
        }
    }
    return text.str();
}
}
