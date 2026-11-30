#include <windows.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <future>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
using Clock = std::chrono::steady_clock;
using Payload = std::array<unsigned char, 256>;

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}
void Native(BOOL result, const char* operation)
{
    if (!result)
        throw std::runtime_error(std::string(operation) + ": " + std::to_string(GetLastError()));
}
struct Handle
{
    HANDLE value;
    explicit Handle(HANDLE handle) : value(handle)
    {
        Native(value != nullptr && value != INVALID_HANDLE_VALUE, "Open native handle");
    }
    ~Handle() { CloseHandle(value); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
};
double Ms(Clock::duration duration)
{
    return std::chrono::duration<double, std::milli>(duration).count();
}
std::uint64_t Cpu()
{
    FILETIME creation{}, exit{}, kernel{}, user{};
    Native(GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user), "GetProcessTimes");
    ULARGE_INTEGER k{}, u{};
    k.LowPart = kernel.dwLowDateTime; k.HighPart = kernel.dwHighDateTime;
    u.LowPart = user.dwLowDateTime; u.HighPart = user.dwHighDateTime;
    return k.QuadPart + u.QuadPart;
}

struct ReadContext
{
    HANDLE receiver;
    DWORD size;
    std::vector<Payload>& payloads;
    std::vector<Clock::time_point>& arrival;
    std::vector<DWORD> lengths;
    OVERLAPPED operation{};
    std::size_t count = 0;
    DWORD error = ERROR_SUCCESS;

    ReadContext(HANDLE h, DWORD bytes, std::vector<Payload>& data, std::vector<Clock::time_point>& times)
        : receiver(h), size(bytes), payloads(data), arrival(times), lengths(data.size()) {}

    void Arm()
    {
        operation = {};
        operation.hEvent = reinterpret_cast<HANDLE>(this);
        if (!ReadFileEx(receiver, payloads[count].data(), size, &operation, Complete))
            error = GetLastError();
    }
    static VOID CALLBACK Complete(DWORD status, DWORD bytes, LPOVERLAPPED overlapped)
    {
        auto& self = *reinterpret_cast<ReadContext*>(overlapped->hEvent);
        if (status != ERROR_SUCCESS)
        {
            self.error = status;
            return;
        }
        self.arrival[self.count] = Clock::now();
        self.lengths[self.count++] = bytes;
        if (self.count < self.payloads.size()) self.Arm();
    }
    void Run(const HANDLE ready)
    {
        Arm();
        SetEvent(ready);
        while (count < payloads.size() && error == ERROR_SUCCESS)
            SleepEx(INFINITE, TRUE);
        Require(error == ERROR_SUCCESS, ("ReadFileEx error: " + std::to_string(error)).c_str());
        for (DWORD bytes : lengths) Require(bytes == size, "ReadFileEx datagram length");
    }
};

void ReadEvents(HANDLE receiver, DWORD size, std::vector<Payload>& payloads,
    std::vector<Clock::time_point>& arrival, HANDLE ready)
{
    Handle event(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    for (std::size_t i = 0; i < payloads.size(); ++i)
    {
        ResetEvent(event.value);
        OVERLAPPED operation{};
        operation.hEvent = event.value;
        DWORD bytes = 0;
        const BOOL started = ReadFile(receiver, payloads[i].data(), size, &bytes, &operation);
        if (!started && GetLastError() != ERROR_IO_PENDING)
        {
            if (i == 0) SetEvent(ready);
            throw std::runtime_error("ReadFile: " + std::to_string(GetLastError()));
        }
        if (i == 0) SetEvent(ready);
        Native(GetOverlappedResult(receiver, &operation, &bytes, TRUE), "GetOverlappedResult");
        arrival[i] = Clock::now();
        Require(bytes == size, "ReadFile datagram length");
    }
}

struct WriteContext
{
    std::size_t completed = 0;
    DWORD error = ERROR_SUCCESS;
    DWORD size;
    static VOID CALLBACK Complete(DWORD status, DWORD bytes, LPOVERLAPPED overlapped)
    {
        auto& self = *reinterpret_cast<WriteContext*>(overlapped->hEvent);
        ++self.completed;
        if (status != ERROR_SUCCESS) self.error = status;
        else if (bytes != self.size) self.error = ERROR_WRITE_FAULT;
    }
};

template<bool readEx, bool writeEx>
void Measure(DWORD count, DWORD size, unsigned round)
{
    const std::wstring slot = LR"(\\.\mailslot\AtomDL\CompletionBenchmark-)" +
        std::to_wstring(GetCurrentProcessId());
    // Finite read timeout is a test termination condition, not a polling interval.
    Handle receiver(CreateMailslotW(slot.c_str(), size, 5000, nullptr));
    Handle sender(CreateFileW(slot.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | (writeEx ? FILE_FLAG_OVERLAPPED : 0), nullptr));
    Handle ready(CreateEventW(nullptr, TRUE, FALSE, nullptr));

    std::vector<Payload> outgoing(count), incoming(count);
    std::vector<Clock::time_point> sent(count), arrival(count);
    // All asynchronous write buffers and OVERLAPPED records remain alive through callback drain.
    std::vector<OVERLAPPED> writes(writeEx ? count : 0);
    WriteContext writeContext{0, ERROR_SUCCESS, size};
    for (DWORD i = 0; i < count; ++i)
    {
        std::memcpy(outgoing[i].data(), &i, sizeof(i));
        for (DWORD j = sizeof(i); j < size; ++j)
            outgoing[i][j] = static_cast<unsigned char>(i + j);
        if constexpr (writeEx) writes[i].hEvent = reinterpret_cast<HANDLE>(&writeContext);
    }

    const auto cpu = Cpu();
    auto reader = std::async(std::launch::async, [&] {
        if constexpr (readEx)
        {
            ReadContext context(receiver.value, size, incoming, arrival);
            context.Run(ready.value);
        }
        else ReadEvents(receiver.value, size, incoming, arrival, ready.value);
    });
    Require(WaitForSingleObject(ready.value, 10000) == WAIT_OBJECT_0, "Reader readiness deadline");
    const auto began = Clock::now();
    DWORD submitted = 0, submitError = ERROR_SUCCESS;
    for (DWORD i = 0; i < count; ++i)
    {
        sent[i] = Clock::now();
        BOOL result;
        if constexpr (writeEx)
            result = WriteFileEx(sender.value, outgoing[i].data(), size, &writes[i], WriteContext::Complete);
        else
        {
            DWORD bytes = 0;
            result = WriteFile(sender.value, outgoing[i].data(), size, &bytes, nullptr);
        }
        // Test instrumentation only. A failed submission cannot produce a callback.
        if (!result)
        {
            submitError = GetLastError();
            break;
        }
        ++submitted;
    }
    const auto submissionEnd = Clock::now();
    if constexpr (writeEx)
    {
        // Drain native APC completions once after submission, never once per message.
        while (writeContext.completed < submitted)
            SleepEx(INFINITE, TRUE);
    }
    const auto writerEnd = Clock::now();
    if (submitError != ERROR_SUCCESS)
        throw std::runtime_error("Write submission: " + std::to_string(submitError));
    Require(writeContext.error == ERROR_SUCCESS, "WriteFileEx completion error");
    reader.get();
    const auto end = Clock::now();
    const auto cpuTicks = Cpu() - cpu;
    std::vector<double> latency(count);
    for (DWORD i = 0; i < count; ++i)
    {
        Require(std::equal(outgoing[i].begin(), outgoing[i].begin() + size, incoming[i].begin()),
            "Exact datagram payload and ordering");
        latency[i] = Ms(arrival[i] - sent[i]);
    }
    std::sort(latency.begin(), latency.end());
    const auto percentile = [&](unsigned p) { return latency[(count * p + 99) / 100 - 1]; };
    const double receivedMs = Ms(arrival.back() - began);
    std::cout << std::setprecision(9)
        << "{\"experiment\":\"mailslot_completion\",\"read\":\"" << (readEx ? "ReadFileEx" : "ReadFile")
        << "\",\"write\":\"" << (writeEx ? "WriteFileEx" : "WriteFile") << "\",\"round\":" << round
        << ",\"messages\":" << count << ",\"message_bytes\":" << size
        << ",\"submission_ms\":" << Ms(submissionEnd - began)
        << ",\"writer_completion_ms\":" << Ms(writerEnd - began)
        << ",\"receiver_completion_ms\":" << receivedMs << ",\"elapsed_ms\":" << Ms(end - began)
        << ",\"messages_per_second\":" << count * 1000.0 / receivedMs
        << ",\"median_ms\":" << percentile(50) << ",\"p95_ms\":" << percentile(95)
        << ",\"p99_ms\":" << percentile(99) << ",\"cpu_ms\":" << cpuTicks / 10000.0
        << ",\"write_callbacks\":" << writeContext.completed << ",\"missing\":0,\"out_of_order\":0}\n";
}
}

int main(int argc, char** argv)
{
    try
    {
        Require(argc == 3, "Specify count and bytes");
        const DWORD count = std::stoul(argv[1]), size = std::stoul(argv[2]);
        Require(count > 0 && size >= sizeof(DWORD) && size <= sizeof(Payload), "Workload");
        unsigned failures = 0;
        for (unsigned round = 0; round < 3; ++round)
            for (unsigned order = 0; order < 4; ++order)
            {
                const unsigned mode = (round + order) % 4;
                try
                {
                    switch (mode)
                    {
                    case 0: Measure<false, false>(count, size, round + 1); break;
                    case 1: Measure<true, false>(count, size, round + 1); break;
                    case 2: Measure<false, true>(count, size, round + 1); break;
                    case 3: Measure<true, true>(count, size, round + 1); break;
                    }
                }
                catch (const std::exception& error)
                {
                    ++failures;
                    std::cerr << "profile=" << mode << " round=" << round + 1 << " error=" << error.what() << '\n';
                }
            }
        return failures == 0 ? 0 : 1;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
