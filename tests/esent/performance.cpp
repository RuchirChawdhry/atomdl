#include "DownloadStore.h"
#include "StorageTransaction.h"
#include "TestDirectory.h"
#include "ChildProcess.h"
#include <psapi.h>
#include <chrono>
#include <iostream>
#include <iomanip>
#include <numeric>
#include <algorithm>
#include <random>

using Clock = std::chrono::steady_clock;

double Milliseconds(Clock::time_point start)
{
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

void Memory(const char* stage)
{
    PROCESS_MEMORY_COUNTERS_EX memory{};
    memory.cb = sizeof(memory);
    Require(GetProcessMemoryInfo(GetCurrentProcess(),
        reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory)) != FALSE, "Process memory");
    std::cout << "memory_stage=" << stage << " working_set_bytes=" << memory.WorkingSetSize
              << " private_bytes=" << memory.PrivateUsage
              << " peak_working_set_bytes=" << memory.PeakWorkingSetSize << '\n';
}

void Rate(const char* operation, int count, double ms)
{
    std::cout << "operation=" << operation << " count=" << count << " elapsed_ms=" << ms
              << " operations_per_second=" << count * 1000.0 / ms << '\n';
}

storage::DownloadRecord Sample(int i)
{
    storage::DownloadRecord record;
    record.url = L"https://example.com/download/" + std::to_wstring(i) + L".zip";
    record.filename = std::to_wstring(i) + L".zip";
    record.destinationPath = L"C:\\Downloads\\" + record.filename;
    record.status = i % 2 ? DownloadStatus::Completed : DownloadStatus::Queued;
    record.totalBytes = 10000000LL + i;
    record.downloadedBytes = i % 2 ? *record.totalBytes : 0;
    record.dateAdded = 134405280000000000LL + i;
    record.dateModified = record.dateAdded;
    return record;
}

void Benchmark(int count)
{
    const TestDirectory directory(L"performance");
    Memory("before_open");
    EsentDatabase database(DatabasePaths::Create(directory.path));
    {
        storage::DownloadStore store(database);
        Memory("after_open");
        std::vector<std::int32_t> ids;
        ids.reserve(count);
        auto start = Clock::now();
        // One durable outer commit per 1000 inserts; inner operations use nested JET transactions.
        for (int offset = 0; offset < count; offset += 1000)
        {
            storage::StorageTransaction batch(database.Session());
            for (int i = offset; i < (std::min)(offset + 1000, count); ++i)
                ids.push_back(store.Insert(Sample(i)));
            batch.Commit();
        }
        Rate("insert_batch1000", count, Milliseconds(start));
        Memory("after_insert");

        std::vector<int> order(count);
        std::iota(order.begin(), order.end(), 0);
        std::mt19937 random(42);
        std::shuffle(order.begin(), order.end(), random);
        start = Clock::now();
        for (const int i : order)
            Require(store.Get(ids[i])->totalBytes == 10000000LL + i, "Indexed lookup value");
        Rate("indexed_lookup", count, Milliseconds(start));

        start = Clock::now();
        {
            const auto records = store.Enumerate();
            Require(records.size() == static_cast<std::size_t>(count), "Enumeration size");
            Rate("enumerate", count, Milliseconds(start));
            Memory("enumerated");
        }
        start = Clock::now();
        {
            const auto records = store.ByStatus(DownloadStatus::Completed);
            Require(records.size() == static_cast<std::size_t>(count / 2), "Status range size");
            Rate("status_range", count / 2, Milliseconds(start));
        }
        const int updates = 1000;
        start = Clock::now();
        for (int i = 0; i < updates; ++i)
        {
            storage::DownloadRecord record = Sample(i);
            record.id = ids[i];
            record.downloadedBytes = 1234;
            record.dateModified += 1000;
            Require(store.Update(record), "Durable update");
        }
        Rate("update_individual_commit", updates, Milliseconds(start));
        Require(store.Get(ids[updates - 1])->downloadedBytes == 1234, "Updated value");
        Memory("after_update");
    }
    database.Close();
    std::cout << "dataset=" << count << " database_bytes=" << std::filesystem::file_size(directory.path / L"AtomDL.edb") << '\n';
}
int main()
{
    try
    {
        std::cout << std::fixed << std::setprecision(3);
        for (const int count : {10000, 100000})
        {
            std::cout << "benchmark_dataset=" << count << '\n';
            Benchmark(count);
        }
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
