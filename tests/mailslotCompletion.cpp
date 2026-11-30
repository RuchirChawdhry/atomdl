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

// Each slot owns its buffer until Windows invokes its completion routine.
// All submissions and APCs run on the same writer thread, so no lock is needed.
struct WritePool;
struct WriteSlot
{
    OVERLAPPED operation{};
    Payload payload{};
    WritePool* owner = nullptr;
    DWORD index = 0;
};
struct WritePool
{
    std::vector<WriteSlot> slots;
    std::vector<DWORD> available;
    DWORD size;
    DWORD error = ERROR_SUCCESS;
    DWORD completed = 0;
    DWORD peak = 0;
    DWORD waits = 0;

    WritePool(DWORD capacity, DWORD bytes) : slots(capacity), size(bytes)
    {
        available.reserve(capacity);
        for (DWORD i = capacity; i > 0; --i)
        {
            auto& slot = slots[i - 1];
            slot.owner = this;
            slot.index = i - 1;
            available.push_back(i - 1);
        }
    }
    WriteSlot& Acquire()
    {
        while (available.empty())
        {
            ++waits;
            SleepEx(INFINITE, TRUE);
        }
        const DWORD index = available.back();
        available.pop_back();
        peak = (std::max)(peak, static_cast<DWORD>(slots.size() - available.size()));
        return slots[index];
    }
    static VOID CALLBACK Complete(DWORD status, DWORD bytes, LPOVERLAPPED operation)
    {
        auto& slot = *reinterpret_cast<WriteSlot*>(operation->hEvent);
        auto& pool = *slot.owner;
        if (status != ERROR_SUCCESS) pool.error = status;
        else if (bytes != pool.size) pool.error = ERROR_WRITE_FAULT;
        ++pool.completed;
        pool.available.push_back(slot.index);
    }
    void Drain(DWORD submitted)
    {
        while (completed < submitted)
            SleepEx(INFINITE, TRUE);
    }
    std::size_t StorageBytes() const
    {
        return slots.capacity() * sizeof(WriteSlot) + available.capacity() * sizeof(DWORD);
    }
};

void Fill(Payload& payload, DWORD index, DWORD size)
{
    std::memcpy(payload.data(), &index, sizeof(index));
    for (DWORD j = sizeof(index); j < size; ++j)
        payload[j] = static_cast<unsigned char>(index + j);
}

void MeasurePool(DWORD count, DWORD size, DWORD capacity, unsigned round)
{
    const std::wstring slot = LR"(\\.\mailslot\AtomDL\WritePoolBenchmark-)" +
        std::to_wstring(GetCurrentProcessId());
    Handle receiver(CreateMailslotW(slot.c_str(), size, 5000, nullptr));
    Handle sender(CreateFileW(slot.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, nullptr));
    Handle ready(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    std::vector<Payload> incoming(count);
    std::vector<Clock::time_point> sent(count), arrival(count);
    WritePool pool(capacity, size);
    const auto cpu = Cpu();
    auto reader = std::async(std::launch::async, [&] {
        ReadEvents(receiver.value, size, incoming, arrival, ready.value);
    });
    Require(WaitForSingleObject(ready.value, 10000) == WAIT_OBJECT_0, "Reader readiness deadline");
    const auto began = Clock::now();
    DWORD submitted = 0, submitError = ERROR_SUCCESS;
    for (DWORD i = 0; i < count; ++i)
    {
        auto& entry = pool.Acquire();
        Fill(entry.payload, i, size);
        entry.operation = {};
        entry.operation.hEvent = reinterpret_cast<HANDLE>(&entry);
        sent[i] = Clock::now();
        if (!WriteFileEx(sender.value, entry.payload.data(), size, &entry.operation, WritePool::Complete))
        {
            submitError = GetLastError();
            pool.available.push_back(entry.index);
            break;
        }
        ++submitted;
    }
    const auto submissionEnd = Clock::now();
    pool.Drain(submitted);
    const auto writerEnd = Clock::now();
    if (submitError != ERROR_SUCCESS)
        throw std::runtime_error("WriteFileEx submission: " + std::to_string(submitError));
    Require(pool.error == ERROR_SUCCESS && pool.completed == count && pool.available.size() == capacity,
        "All native completions returned their slots");
    reader.get();
    const auto end = Clock::now();
    const auto cpuTicks = Cpu() - cpu;
    std::vector<double> latency(count);
    Payload expected{};
    for (DWORD i = 0; i < count; ++i)
    {
        Fill(expected, i, size);
        Require(std::equal(expected.begin(), expected.begin() + size, incoming[i].begin()),
            "Exact pooled datagram payload and ordering");
        latency[i] = Ms(arrival[i] - sent[i]);
    }
    std::sort(latency.begin(), latency.end());
    const auto percentile = [&](unsigned p) { return latency[(count * p + 99) / 100 - 1]; };
    const double receivedMs = Ms(arrival.back() - began);
    const double elapsedMs = Ms(end - began);
    std::cout << std::setprecision(9)
        << "{\"experiment\":\"mailslot_write_pool\",\"read\":\"ReadFile\",\"write\":\"WriteFileEx\""
        << ",\"round\":" << round << ",\"messages\":" << count << ",\"message_bytes\":" << size
        << ",\"pool_capacity\":" << capacity << ",\"pool_bytes\":" << pool.StorageBytes()
        << ",\"peak_slots\":" << pool.peak << ",\"pool_waits\":" << pool.waits
        << ",\"submission_ms\":" << Ms(submissionEnd - began)
        << ",\"writer_completion_ms\":" << Ms(writerEnd - began)
        << ",\"receiver_completion_ms\":" << receivedMs << ",\"elapsed_ms\":" << elapsedMs
        << ",\"messages_per_second\":" << count * 1000.0 / receivedMs
        << ",\"complete_messages_per_second\":" << count * 1000.0 / elapsedMs
        << ",\"median_ms\":" << percentile(50) << ",\"p95_ms\":" << percentile(95)
        << ",\"p99_ms\":" << percentile(99) << ",\"cpu_ms\":" << cpuTicks / 10000.0
        << ",\"write_callbacks\":" << pool.completed << ",\"missing\":0,\"out_of_order\":0}\n";
}

void PoolBenchmark(DWORD count, DWORD size)
{
    // The count-sized control uses identical slot/fill/callback logic, but no reuse.
    const DWORD capacities[] = {count, 1, 16, 64, 256, 1024, 4096};
    for (unsigned round = 0; round < 3; ++round)
        for (unsigned order = 0; order < std::size(capacities); ++order)
            MeasurePool(count, size, capacities[(round + order) % std::size(capacities)], round + 1);
}

}

int main(int argc, char** argv)
{
    try
    {
        Require(argc == 3 || argc == 4, "Specify count and bytes, optionally pool");
        const DWORD count = std::stoul(argv[1]), size = std::stoul(argv[2]);
        Require(count > 0 && size >= sizeof(DWORD) && size <= sizeof(Payload), "Workload");
        if (argc == 4)
        {
            Require(std::string(argv[3]) == "pool", "Unknown benchmark mode");
            PoolBenchmark(count, size);
            return 0;
        }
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
