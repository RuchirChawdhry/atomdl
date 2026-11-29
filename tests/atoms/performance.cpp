#include "GlobalAccess.h"
#include "../esent/ChildProcess.h"
#include <chrono>
#include <iostream>
#include <vector>
#include <thread>
#include <atomic>
#include <unordered_map>
#include <psapi.h>

using Clock = std::chrono::steady_clock;
void Rate(const char* name, std::size_t count, Clock::time_point start)
{
    const double seconds = std::chrono::duration<double>(Clock::now() - start).count();
    std::cout << "operation=" << name << " count=" << count << " elapsed_ms=" << seconds * 1000
        << " per_second=" << count / seconds << '\n';
}
void Memory(const char* stage)
{
    PROCESS_MEMORY_COUNTERS_EX memory{};
    memory.cb = sizeof(memory);
    Require(GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),
        sizeof(memory)) != FALSE, "Process memory");
    std::cout << "memory_stage=" << stage << " working_set=" << memory.WorkingSetSize
        << " private_bytes=" << memory.PrivateUsage << '\n';
}
std::wstring Prefix()
{
    return L"AtomDL.Perf." + std::to_wstring(GetCurrentProcessId()) + L".";
}
void Baseline(bool global, unsigned count)
{
    const auto prefix = Prefix();
    std::vector<std::wstring> names;
    for (unsigned i = 0; i < count; ++i) names.push_back(prefix + std::to_wstring(i));
    std::vector<ATOM> ids;
    ids.reserve(count);
    Memory("before");
    auto start = Clock::now();
    for (const auto& name : names)
    {
        ATOM id = global ? GlobalAddAtomW(name.c_str()) : AddAtomW(name.c_str());
        if (!id)
        {
            for (ATOM owned : ids) { if (global) GlobalDeleteAtom(owned); else DeleteAtom(owned); }
            throw std::runtime_error("Atom add");
        }
        ids.push_back(id);
    }
    Rate(global ? "global_add" : "local_add", count, start);
    Memory("populated");
    start = Clock::now();
    for (unsigned r = 0; r < 20; ++r)
        for (unsigned i = 0; i < count; ++i)
            Require((global ? GlobalFindAtomW(names[i].c_str()) : FindAtomW(names[i].c_str())) == ids[i], "Find");
    Rate(global ? "global_find" : "local_find", count * 20, start);
    start = Clock::now();
    for (ATOM id : ids) { if (global) GlobalDeleteAtom(id); else DeleteAtom(id); }
    Rate(global ? "global_delete" : "local_delete", count, start);
}
void Capacity()
{
    const auto prefix = Prefix();
    std::vector<ATOM> ids;
    Memory("before_capacity");
    for (unsigned i = 0; i < 20000; ++i)
    {
        const ATOM id = AddAtomW((prefix + std::to_wstring(i)).c_str());
        if (!id) break;
        ids.push_back(id);
    }
    const DWORD error = GetLastError();
    Memory("full_local_table");
    std::cout << "local_capacity=" << ids.size() << " last_error=" << error << '\n';
    Require(!ids.empty(), "Local capacity");
    for (ATOM id : ids) DeleteAtom(id);
    Require(!FindAtomW((prefix + L"0").c_str()), "Capacity cleanup");
}
void Concurrent(bool global)
{
    const auto prefix = Prefix();
    {
        const atoms::Scope scope = global ? atoms::Scope::Global : atoms::Scope::Local;
        atoms::Atom anchor(scope, prefix.c_str());
        std::atomic<unsigned> errors{0};
        for (unsigned threads : {1u, 4u, 8u})
        {
            auto start = Clock::now();
            std::vector<std::thread> workers;
            for (unsigned n = 0; n < threads; ++n)
                workers.emplace_back([&] {
                    for (unsigned i = 0; i < 10000; ++i)
                    {
                        const ATOM id = global ? GlobalAddAtomW(prefix.c_str()) : AddAtomW(prefix.c_str());
                        if (id != anchor.Id() || atoms::Find(scope, prefix.c_str()) != anchor.Id()) ++errors;
                        if (id) { if (global) GlobalDeleteAtom(id); else DeleteAtom(id); }
                    }
                });
            for (auto& worker : workers) worker.join();
            Rate(global ? "global_concurrent_add_find_delete" : "local_concurrent_add_find_delete", threads * 10000, start);
            std::cout << "threads=" << threads << " errors=" << errors.load() << '\n';
        }
        Require(errors == 0, "Concurrent identity");
    }
}
void Interning()
{
    const auto prefix = Prefix();
    std::vector<std::wstring> names;
    for (unsigned i = 0; i < 4000; ++i) names.push_back(prefix + std::to_wstring(i));
    std::unordered_map<std::wstring, unsigned> strings;
    auto start = Clock::now();
    for (unsigned i = 0; i < names.size(); ++i) strings.emplace(names[i], i);
    Rate("map_insert", names.size(), start);
    start = Clock::now();
    for (unsigned r = 0; r < 20; ++r)
        for (unsigned i = 0; i < names.size(); ++i) Require(strings.at(names[i]) == i, "Map lookup");
    Rate("map_string_lookup", names.size() * 20, start);
    std::vector<ATOM> ids;
    std::unordered_map<ATOM, unsigned> indexed;
    for (unsigned i = 0; i < names.size(); ++i)
    {
        const ATOM id = AddAtomW(names[i].c_str());
        Require(id != 0, "Intern atom");
        ids.push_back(id);
        indexed.emplace(id, i);
    }
    start = Clock::now();
    for (unsigned r = 0; r < 20; ++r)
        for (unsigned i = 0; i < names.size(); ++i) Require(indexed.at(ids[i]) == i, "Atom-key map");
    Rate("map_atom_lookup", names.size() * 20, start);
    for (ATOM id : ids) DeleteAtom(id);
    Baseline(false, 4000);
}
void Properties()
{
    HWND window = CreateWindowExW(0, L"STATIC", L"AtomDL property benchmark",
        WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    Require(window != nullptr, "Window");
    atoms::Atom key(atoms::Scope::Global, L"AtomDL.Benchmark.Property");
    const HANDLE value = reinterpret_cast<HANDLE>(42);
    Require(SetPropW(window, key.Key(), value), "SetProp");
    SetWindowLongPtrW(window, GWLP_USERDATA, 42);
    constexpr unsigned count = 200000;
    auto start = Clock::now();
    for (unsigned i = 0; i < count; ++i)
        Require(GetPropW(window, key.Key()) == value, "Atom property");
    Rate("getprop_atom", count, start);
    start = Clock::now();
    for (unsigned i = 0; i < count; ++i)
        Require(GetPropW(window, L"AtomDL.Benchmark.Property") == value, "String property");
    Rate("getprop_string", count, start);
    start = Clock::now();
    for (unsigned i = 0; i < count; ++i)
        Require(GetWindowLongPtrW(window, GWLP_USERDATA) == 42, "Window userdata");
    Rate("getwindowlongptr", count, start);
    volatile ULONG_PTR member = 42;
    start = Clock::now();
    for (unsigned i = 0; i < count; ++i) Require(member == 42, "Member");
    Rate("direct_volatile_member", count, start);
    RemovePropW(window, key.Key());
    DestroyWindow(window);
}
int wmain(int argc, wchar_t** argv)
{
    try
    {
        Require(argc >= 2, "Mode");
        const std::wstring mode(argv[1]);
        if (mode == L"baseline") Baseline(false, 4000);
        else if (mode == L"global_baseline")
        {
            if (const int access = GlobalExperimentAccess()) return access;
            Baseline(true, 128);
        }
        else if (mode == L"capacity") Capacity();
        else if (mode == L"concurrent") Concurrent(false);
        else if (mode == L"global_concurrent")
        {
            if (const int access = GlobalExperimentAccess()) return access;
            Concurrent(true);
        }
        else if (mode == L"buckets")
        {
            Require(argc == 3, "Bucket count");
            const DWORD buckets = std::stoul(argv[2]);
            Require(InitAtomTable(buckets), "InitAtomTable");
            std::cout << "requested_buckets=" << buckets << '\n';
            Baseline(false, 8000);
        }
        else if (mode == L"interning") Interning();
        else if (mode == L"properties")
        {
            if (const int access = GlobalExperimentAccess()) return access;
            Properties();
        }
        else throw std::runtime_error("Unknown mode");
        return 0;
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
