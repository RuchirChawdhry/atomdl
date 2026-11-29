#include "ConfigurationProfiles.h"
#include "DownloadStore.h"
#include "StorageTransaction.h"
#include "EsentError.h"
#include "TestDirectory.h"
#include "ChildProcess.h"
#include "PersistentSample.h"
#include <psapi.h>
#include <tlhelp32.h>
#include <winver.h>
#include <chrono>
#include <iostream>
#include <iomanip>
#include <numeric>
#include <algorithm>
#include <random>

using Clock = std::chrono::steady_clock;

constexpr Parameter observed[] = {
    PARAM(Configuration, 0), PARAM(EnableAdvanced, 0), PARAM(DatabasePageSize, 0),
    PARAM(CacheSize, 0), PARAM(CacheSizeMin, 0), PARAM(CacheSizeMax, 0),
    PARAM(EnableFileCache, 0), PARAM(EnableViewCache, 0), PARAM(LRUKHistoryMax, 0),
    PARAM(PageHintCacheSize, 0), PARAM(MaxVerPages, 0), PARAM(GlobalMinVerPages, 0),
    PARAM(DbExtensionSize, 0), PARAM(PageTempDBMin, 0), PARAM(EnableOnlineDefrag, 0),
    PARAM(EnableIndexChecking, 0), PARAM(CircularLog, 0), PARAM(LogFileSize, 0),
    PARAM(LogBuffers, 0), PARAM(CheckpointDepthMax, 0), PARAM(LogFileCreateAsynch, 0),
    PARAM(CommitDefault, 0), PARAM(OutstandingIOMax, 0), PARAM(MaxCoalesceReadSize, 0),
    PARAM(MaxCoalesceWriteSize, 0), PARAM(StartFlushThreshold, 0), PARAM(StopFlushThreshold, 0),
    PARAM(MaxSessions, 0), PARAM(MaxOpenTables, 0), PARAM(MaxCursors, 0),
    PARAM(MaxTemporaryTables, 0), PARAM(CachedClosedTables, 0), PARAM(DisablePerfmon, 0),
    PARAM(NoInformationEvent, 0)
};

double Ms(Clock::time_point start)
{
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

JET_ERR ReadParameter(JET_SESID session, unsigned long id, JET_API_PTR& value)
{
    const JET_ERR result = JetGetSystemParameterW(0, session, id, &value, nullptr, 0);
    if (result < 0 && session != 0)
        return JetGetSystemParameterW(0, 0, id, &value, nullptr, 0);
    return result;
}

void Dump(const char* stage, JET_SESID session = 0)
{
    for (const Parameter& parameter : observed)
    {
        JET_API_PTR value = 0;
        const JET_ERR result = ReadParameter(session, parameter.id, value);
        std::cout << "parameter stage=" << stage << " name=" << parameter.name
                  << " jet=" << result;
        if (result >= 0)
            std::cout << " value=" << value;
        std::cout << '\n';
    }
    wchar_t recovery[64]{};
    const JET_ERR result = JetGetSystemParameterW(0, session, JET_paramRecovery, nullptr, recovery, sizeof(recovery));
    std::cout << "parameter stage=" << stage << " name=Recovery jet=" << result;
    if (result >= 0)
    {
        // The setting is an engine-defined string. Preserve its spelling.
        for (const wchar_t* character = recovery; *character; ++character)
        {
            if (character == recovery)
                std::cout << " value=";
            std::cout << static_cast<char>(*character);
        }
    }
    std::cout << '\n';
}

bool Apply(const Profile& profile)
{
    for (const Parameter& parameter : profile.parameters)
    {
        const JET_ERR result = JetSetSystemParameterW(nullptr, 0, parameter.id, parameter.value, nullptr);
        std::cout << "set name=" << parameter.name << " requested=" << parameter.value << " jet=" << result << '\n';
        if (result < 0)
            return false;
    }
    return true;
}

bool Effective(const Profile& profile, JET_SESID session)
{
    bool matched = true;
    for (const Parameter& parameter : profile.parameters)
    {
        JET_API_PTR value = 0;
        const JET_ERR result = ReadParameter(session, parameter.id, value);
        const bool equal = result >= 0 && value == parameter.value;
        std::cout << "effective name=" << parameter.name << " requested=" << parameter.value
                  << " actual=" << value << " jet=" << result << " match=" << equal << '\n';
        matched = matched && equal;
    }
    return matched;
}

void Version(JET_SESID session)
{
    unsigned long version = 0;
    CheckJet(JetGetVersion(session, &version), "JetGetVersion");
    std::cout << "jet_version=" << version << '\n';
    wchar_t path[MAX_PATH]{};
    if (!GetModuleFileNameW(GetModuleHandleW(L"esent.dll"), path, MAX_PATH))
        return;
    DWORD ignored = 0;
    const DWORD bytes = GetFileVersionInfoSizeW(path, &ignored);
    std::vector<std::byte> buffer(bytes);
    VS_FIXEDFILEINFO* info = nullptr;
    UINT size = 0;
    if (bytes && GetFileVersionInfoW(path, 0, bytes, buffer.data()) &&
        VerQueryValueW(buffer.data(), L"\\", reinterpret_cast<void**>(&info), &size))
        std::cout << "esent_dll_version=" << HIWORD(info->dwFileVersionMS) << '.'
                  << LOWORD(info->dwFileVersionMS) << '.' << HIWORD(info->dwFileVersionLS)
                  << '.' << LOWORD(info->dwFileVersionLS) << '\n';
}

void Memory(const char* stage)
{
    PROCESS_MEMORY_COUNTERS_EX memory{};
    memory.cb = sizeof(memory);
    Require(GetProcessMemoryInfo(GetCurrentProcess(),
        reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory)) != FALSE, "Process memory");
    IO_COUNTERS io{};
    Require(GetProcessIoCounters(GetCurrentProcess(), &io) != FALSE, "Process IO");
    std::cout << "memory stage=" << stage << " working_set=" << memory.WorkingSetSize
              << " private_bytes=" << memory.PrivateUsage << " peak=" << memory.PeakWorkingSetSize
              << " page_faults=" << memory.PageFaultCount << " read_bytes=" << io.ReadTransferCount
              << " write_bytes=" << io.WriteTransferCount << '\n';
}

std::uint64_t Cpu()
{
    FILETIME created{}, exited{}, kernel{}, user{};
    Require(GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user) != FALSE, "Process times");
    return (static_cast<std::uint64_t>(kernel.dwHighDateTime) << 32 | kernel.dwLowDateTime) +
           (static_cast<std::uint64_t>(user.dwHighDateTime) << 32 | user.dwLowDateTime);
}

void Idle()
{
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    Require(snapshot != INVALID_HANDLE_VALUE, "Thread snapshot");
    THREADENTRY32 entry{sizeof(entry)};
    int threads = 0;
    if (Thread32First(snapshot, &entry))
        do { if (entry.th32OwnerProcessID == GetCurrentProcessId()) ++threads; }
        while (Thread32Next(snapshot, &entry));
    CloseHandle(snapshot);
    const std::uint64_t before = Cpu();
    const auto start = Clock::now();
    Sleep(1000);
    std::cout << "idle threads=" << threads << " cpu_ms=" << (Cpu() - before) / 10000.0
              << " wall_ms=" << Ms(start) << '\n';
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

void Footprint(const std::filesystem::path& root, const char* stage)
{
    std::uintmax_t bytes = 0, logs = 0;
    int logFiles = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root))
    {
        if (!entry.is_regular_file())
            continue;
        bytes += entry.file_size();
        if (entry.path().parent_path().filename() == L"logs")
        {
            logs += entry.file_size();
            ++logFiles;
        }
    }
    std::cout << "footprint stage=" << stage << " total_bytes=" << bytes
              << " log_bytes=" << logs << " log_files=" << logFiles
              << " database_bytes=" << std::filesystem::file_size(root / L"AtomDL.edb") << '\n';
}

int Benchmark(const Profile& profile, int count, const DatabasePaths& paths)
{
    Memory("before_open");
    const auto opened = Clock::now();
    EsentDatabase database(paths);
    std::cout << "open_ms=" << Ms(opened) << '\n';
    Version(database.Session());
    Dump("after_init", database.Session());
    if (!Effective(profile, database.Session()))
    {
        database.Close();
        std::cout << "outcome=ineffective\n";
        return 2;
    }
    {
        storage::DownloadStore store(database);
        Memory("after_open");
        Idle();
        std::vector<std::int32_t> ids;
        ids.reserve(count);
        auto start = Clock::now();
        for (int offset = 0; offset < count; offset += 1000)
        {
            storage::StorageTransaction batch(database.Session());
            for (int i = offset; i < (std::min)(offset + 1000, count); ++i)
                ids.push_back(store.Insert(Sample(i)));
            batch.Commit();
        }
        Rate("insert_batch1000", count, Ms(start));
        Memory("after_insert");
        std::vector<int> order(count);
        std::iota(order.begin(), order.end(), 0);
        std::mt19937 random(42);
        std::shuffle(order.begin(), order.end(), random);
        start = Clock::now();
        for (const int i : order)
            Require(store.Get(ids[i]) == [&] { auto record = Sample(i); record.id = ids[i]; return record; }(), "Indexed lookup exact value");
        Rate("indexed_lookup", count, Ms(start));
        start = Clock::now();
        {
            const auto records = store.Enumerate();
            Require(records.size() == static_cast<std::size_t>(count), "Enumeration size");
            Rate("enumerate", count, Ms(start));
            Memory("enumerated");
        }
        start = Clock::now();
        Require(store.ByStatus(DownloadStatus::Completed).size() == static_cast<std::size_t>(count / 2), "Status range size");
        Rate("status_range", count / 2, Ms(start));
        start = Clock::now();
        for (int offset = 0; offset < profile.updates; offset += profile.batch)
        {
            // Outermost transaction controls durability; store operations use nested transactions.
            CheckJet(JetBeginTransaction(database.Session()), "Begin update batch");
            for (int i = offset; i < (std::min)(offset + profile.batch, profile.updates); ++i)
            {
                const int index = i % count;
                auto record = Sample(index);
                record.id = ids[index];
                record.downloadedBytes = i + 1;
                record.dateModified += i + 1;
                Require(store.Update(record), "Update");
            }
            CheckJet(JetCommitTransaction(database.Session(), (profile.lazy || profile.mixed) ? JET_bitCommitLazyFlush : 0), "Commit update batch");
        }
        Rate("updates", profile.updates, Ms(start));
        if (profile.mixed)
        {
            const std::int32_t marker = store.Insert(PersistentSample(0));
            Require(store.Delete(marker), "Durable catalog mutation");
            std::cout << "mixed_durable_catalog=passed\n";
        }
        Require(store.Get(ids[(profile.updates - 1) % count])->downloadedBytes == profile.updates, "Updated value");
        // Verify update/delete/rollback on the exact configured engine.
        const auto original = store.Get(ids[0]);
        {
            storage::StorageTransaction transaction(database.Session());
            Require(store.Delete(ids[0]), "Delete in transaction");
            Require(!store.Get(ids[0]), "Deleted key absent");
            transaction.Rollback();
        }
        Require(store.Get(ids[0]) == original, "Rollback restored record");
        Require(store.Ordered(storage::DownloadOrder::TotalBytes).size() == static_cast<std::size_t>(count), "Size index");
        std::cout << "configured_crud_rollback=passed\n";
        Memory("after_update");
        Dump("after_workload", database.Session());
    }
    database.Close();
    Footprint(paths.root, "closed");
    return 0;
}

int CrashChild(const Profile& profile, const wchar_t* root, const wchar_t* eventName)
{
    if (!Apply(profile))
        return 2;
    HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, eventName);
    Require(event != nullptr, "Open crash event");
    EsentDatabase database(DatabasePaths::Create(root));
    storage::DownloadStore store(database);
    if (profile.lazy || profile.mixed)
    {
        auto first = store.Enumerate().front();
        const std::int64_t prior = first.downloadedBytes;
        for (int offset = 0; offset < 1000; offset += profile.batch)
        {
            CheckJet(JetBeginTransaction(database.Session()), "Crash progress batch");
            for (int i = offset; i < (std::min)(offset + profile.batch, 1000); ++i)
            {
                first.downloadedBytes = 2000000 + i;
                Require(store.Update(first), "Crash progress update");
            }
            CheckJet(JetCommitTransaction(database.Session(), JET_bitCommitLazyFlush), "Crash lazy commit");
        }
        std::cout << "lazy_before=" << prior << " lazy_last_attempt=2000999\n";
        Require(SetEvent(event) != FALSE, "Signal lazy commit");
        CloseHandle(event);
        Sleep(INFINITE);
        return 1;
    }
    storage::DownloadRecord marker = PersistentSample(0);
    marker.id = store.Insert(marker);
    storage::StorageTransaction pending(database.Session());
    marker.status = DownloadStatus::Failed;
    marker.errorCode = 42;
    Require(store.Update(marker), "Pending update");
    Require(store.Insert(PersistentSample(1)) > 0, "Pending insert");
    Require(SetEvent(event) != FALSE, "Signal pending transaction");
    CloseHandle(event);
    Sleep(INFINITE);
    return 1;
}

void Recovery(const wchar_t* executable, const std::string& name, const DatabasePaths& paths, int count, const Profile& profile)
{
    const std::wstring eventName = L"Local\\AtomDL-ConfigRecovery-" + std::to_wstring(GetCurrentProcessId());
    HANDLE event = CreateEventW(nullptr, TRUE, FALSE, eventName.c_str());
    Require(event != nullptr, "Create crash event");
    const std::wstring profileName(name.begin(), name.end());
    ChildProcess child(executable, L"--crash " + profileName + L" \"" + paths.root.wstring() + L"\" \"" + eventName + L"\"");
    HANDLE handles[] = {event, child.Handle()};
    const DWORD result = WaitForMultipleObjects(2, handles, FALSE, 120000);
    CloseHandle(event);
    Require(result == WAIT_OBJECT_0, "Crash child did not reach open transaction");
    child.Kill();
    const auto start = Clock::now();
    EsentDatabase database(paths);
    const double openMs = Ms(start);
    {
        storage::DownloadStore store(database);
        const auto records = store.Enumerate();
        if (profile.lazy || profile.mixed)
        {
            Require(records.size() == static_cast<std::size_t>(count), "Lazy recovery catalog count");
            const auto value = records.front().downloadedBytes;
            Require(value == 1 || (value >= 2000000 && value <= 2000999), "Recovered progress value");
            std::cout << "lazy_recovered_value=" << value << " lazy_last_attempt=2000999\n";
        }
        else
        {
        Require(records.size() == static_cast<std::size_t>(count + 1), "Recovery catalog count");
        storage::DownloadRecord expected = PersistentSample(0);
        expected.id = records.back().id;
        Require(records.back() == expected, "Durable marker and rollback");
        }
    }
    database.Close();
    std::cout << "recovery_open_ms=" << openMs << (profile.lazy || profile.mixed ? " lazy_process_recovery=1\n" : " committed_survived=1 pending_rolled_back=1\n");
    Footprint(paths.root, "recovered");
}

int wmain(int argc, wchar_t** argv)
{
    std::cout << std::unitbuf << std::fixed << std::setprecision(3);
    try
    {
        if (argc == 5 && std::wstring_view(argv[1]) == L"--crash")
        {
            const std::wstring wide(argv[2]);
            return CrashChild(Configuration(std::string(wide.begin(), wide.end())), argv[3], argv[4]);
        }
        Require(argc == 3, "Usage: esentConfiguration profile record-count");
        const std::wstring wide(argv[1]);
        const std::string name(wide.begin(), wide.end());
        const int count = std::stoi(argv[2]);
        Require(count >= 1000 && count % 2 == 0, "Invalid record count");
        const Profile profile = Configuration(name);
        std::cout << "profile=" << name << " records=" << count << " updates=" << profile.updates
                  << " batch=" << profile.batch << " lazy=" << profile.lazy << '\n';
        Dump("before_init");
        if (!Apply(profile))
        {
            std::cout << "outcome=rejected\n";
            return 2;
        }
        Dump("configured");
        const TestDirectory directory(L"configuration");
        const DatabasePaths paths = DatabasePaths::Create(directory.path);
        const int result = Benchmark(profile, count, paths);
        if (result == 0)
        {
            if (profile.recovery)
                Recovery(argv[0], name, paths, count, profile);
            std::cout << "outcome=passed\n";
        }
        return result;
    }
    catch (const std::exception& error)
    {
        std::cerr << "outcome=failed error=" << error.what() << '\n';
        return 1;
    }
}
