#include "BitsManager.h"
#include <bits5_0.h>
#include <winver.h>
#include <iostream>
#include <vector>

void Service()
{
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm)
        throw std::runtime_error("OpenSCManager");
    SC_HANDLE service = OpenServiceW(scm, L"BITS", SERVICE_QUERY_STATUS);
    if (!service)
    {
        CloseServiceHandle(scm);
        throw std::runtime_error("OpenService BITS");
    }
    SERVICE_STATUS_PROCESS state{};
    DWORD bytes = 0;
    const BOOL ok = QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO,
        reinterpret_cast<BYTE*>(&state), sizeof(state), &bytes);
    CloseServiceHandle(service);
    CloseServiceHandle(scm);
    if (!ok)
        throw std::runtime_error("QueryServiceStatusEx");
    std::cout << "service_state=" << state.dwCurrentState << " service_pid=" << state.dwProcessId << '\n';
}

void Version()
{
    wchar_t path[MAX_PATH]{};
    GetSystemDirectoryW(path, MAX_PATH);
    const std::wstring file = std::wstring(path) + L"\\qmgr.dll";
    DWORD handle = 0;
    const DWORD size = GetFileVersionInfoSizeW(file.c_str(), &handle);
    std::vector<BYTE> data(size);
    VS_FIXEDFILEINFO* info = nullptr;
    UINT length = 0;
    if (!size || !GetFileVersionInfoW(file.c_str(), 0, size, data.data()) ||
        !VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &length))
        throw std::runtime_error("QMgr version");
    std::cout << "qmgr_version=" << HIWORD(info->dwFileVersionMS) << '.'
        << LOWORD(info->dwFileVersionMS) << '.' << HIWORD(info->dwFileVersionLS)
        << '.' << LOWORD(info->dwFileVersionLS) << '\n';
}

template<class T> void Probe(IBackgroundCopyJob* job, const char* name)
{
    Microsoft::WRL::ComPtr<T> result;
    const HRESULT status = job->QueryInterface(IID_PPV_ARGS(result.GetAddressOf()));
    std::cout << "interface=" << name << " hresult=" << status << '\n';
}

int main()
{
    try
    {
        Service();
        Version();
        bits::Manager manager;
        Service();
        GUID id{};
        Microsoft::WRL::ComPtr<IBackgroundCopyJob> job;
        bits::Check(manager.Native()->CreateJob(L"AtomDL test B001", BG_JOB_TYPE_DOWNLOAD,
            &id, job.GetAddressOf()), "CreateJob");
        Probe<IBackgroundCopyJob2>(job.Get(), "Job2");
        Probe<IBackgroundCopyJob3>(job.Get(), "Job3");
        Probe<IBackgroundCopyJob4>(job.Get(), "Job4");
        Probe<IBackgroundCopyJob5>(job.Get(), "Job5");
        bits::Check(job->Cancel(), "Cancel test job");
        std::cout << "bits_service_introspection=passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
