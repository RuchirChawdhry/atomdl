#include "Atom.h"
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
int wmain(int argc, wchar_t** argv)
{
    try
    {
        Require(argc >= 2, "Mode");
        const std::wstring mode(argv[1]);
        if (mode == L"baseline") { Baseline(false, 4000); Baseline(true, 128); }
        else if (mode == L"capacity") Capacity();
        else throw std::runtime_error("Unknown mode");
        return 0;
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
