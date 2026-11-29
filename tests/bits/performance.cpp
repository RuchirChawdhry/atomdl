#include "BitsTest.h"
#include "BitsCallback.h"
#include <psapi.h>
#include <atomic>

struct Metrics
{
    std::uint64_t cpu = 0, working = 0, privateBytes = 0;
};
Metrics Measure(HANDLE process)
{
    Metrics result;
    PROCESS_MEMORY_COUNTERS_EX memory{};
    memory.cb = sizeof(memory);
    if (GetProcessMemoryInfo(process, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory)))
    {
        result.working = memory.WorkingSetSize;
        result.privateBytes = memory.PrivateUsage;
    }
    FILETIME created{}, exited{}, kernel{}, user{};
    if (GetProcessTimes(process, &created, &exited, &kernel, &user))
        result.cpu = (static_cast<std::uint64_t>(kernel.dwHighDateTime) << 32 | kernel.dwLowDateTime) +
                     (static_cast<std::uint64_t>(user.dwHighDateTime) << 32 | user.dwLowDateTime);
    return result;
}
HANDLE ServiceProcess()
{
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) return nullptr;
    SC_HANDLE service = OpenServiceW(scm, L"BITS", SERVICE_QUERY_STATUS);
    SERVICE_STATUS_PROCESS status{};
    DWORD bytes = 0;
    if (service)
    {
        QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO, reinterpret_cast<BYTE*>(&status), sizeof(status), &bytes);
        CloseServiceHandle(service);
    }
    CloseServiceHandle(scm);
    return status.dwProcessId ? OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, status.dwProcessId) : nullptr;
}
int main()
{
    try
    {
        const TestDirectory directory(L"bits-perf");
        const auto managerStart = std::chrono::steady_clock::now();
        bits::Manager manager;
        const double managerMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - managerStart).count();
        std::cout << "manager_start_ms=" << managerMs << '\n';
        HANDLE service = ServiceProcess();
        for (const std::size_t mib : {std::size_t{1}, std::size_t{16}, std::size_t{64}})
        {
            HttpServer server(mib * 1024 * 1024);
            for (const BG_JOB_PRIORITY priority : {BG_JOB_PRIORITY_FOREGROUND, BG_JOB_PRIORITY_HIGH})
            {
                // A bounded high-priority background observation, not a guaranteed throughput target.
                TestJob test(manager, server.Url(), directory.path / (std::to_wstring(mib) + L"-" + std::to_wstring(priority) + L".bin"), priority);
                std::atomic<unsigned> notifications{0};
                Microsoft::WRL::ComPtr<bits::Callback> callback;
                callback.Attach(new bits::Callback([&notifications](const GUID&, bits::Notification) { ++notifications; }));
                bits::Register(test.job, callback.Get());
                const Metrics clientBefore = Measure(GetCurrentProcess());
                const Metrics serviceBefore = service ? Measure(service) : Metrics{};
                const auto start = std::chrono::steady_clock::now();
                test.job.Resume();
                const bool done = WaitTransferred(test.job, priority == BG_JOB_PRIORITY_FOREGROUND ? 30000 : 12000);
                const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
                const auto metadata = test.job.Inspect();
                bits::Unregister(test.job);
                const Metrics clientAfter = Measure(GetCurrentProcess());
                const Metrics serviceAfter = service ? Measure(service) : Metrics{};
                std::cout << "bits_perf mib=" << mib << " priority=" << priority << " completed=" << done
                    << " seconds=" << seconds << " bytes=" << metadata.progress.BytesTransferred
                    << " mib_per_s=" << metadata.progress.BytesTransferred / 1048576.0 / seconds
                    << " callbacks=" << notifications.load() << " client_cpu_ms=" << (clientAfter.cpu - clientBefore.cpu) / 10000.0
                    << " client_working_set=" << clientAfter.working << " client_private=" << clientAfter.privateBytes
                    << " service_cpu_ms=" << (serviceAfter.cpu - serviceBefore.cpu) / 10000.0
                    << " service_working_set=" << serviceAfter.working << " service_private=" << serviceAfter.privateBytes
                    << " service_metrics_available=" << (service != nullptr) << '\n';
                if (done)
                {
                    test.job.Complete();
                    Verify(test.path, server.Payload());
                }
                if (priority == BG_JOB_PRIORITY_FOREGROUND) Require(done, "Foreground benchmark");
            }
        }
        if (service) CloseHandle(service);
        return 0;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
