#pragma once
#include "HttpServer.h"
#include "BitsJob.h"
#include "../esent/ChildProcess.h"
#include "../esent/TestDirectory.h"
#include <fstream>
#include <iostream>
#include <chrono>

class TestJob final
{
public:
    TestJob(bits::Manager& manager, const std::wstring& url, const std::filesystem::path& path,
            BG_JOB_PRIORITY priority = BG_JOB_PRIORITY_FOREGROUND)
        : job(bits::Job::Create(manager, L"AtomDL test " + std::to_wstring(GetCurrentProcessId()),
            url, path, priority, true)), path(path) {}
    ~TestJob() { job.Native()->Cancel(); }
    bits::Job job;
    std::filesystem::path path;
};

inline bool WaitTransferred(bits::Job& job, DWORD timeout)
{
    const ULONGLONG start = GetTickCount64();
    while (GetTickCount64() - start < timeout)
    {
        const BG_JOB_STATE state = job.State();
        if (state == BG_JOB_STATE_TRANSFERRED) return true;
        if (state == BG_JOB_STATE_ERROR)
        {
            const auto metadata = job.Inspect();
            std::cerr << "native_error=" << metadata.error << " context=" << metadata.errorContext << '\n';
            return false;
        }
        Sleep(50);
    }
    return false;
}
inline void Verify(const std::filesystem::path& path, const std::vector<char>& expected)
{
    std::ifstream file(path, std::ios::binary);
    const std::vector<char> bytes((std::istreambuf_iterator<char>(file)), {});
    Require(bytes == expected, "Exact payload");
}
