#include "GlobalAccess.h"
#include "../esent/ChildProcess.h"
#include <iostream>

int wmain(int argc, wchar_t** argv)
{
    try
    {
        if (argc == 3 && std::wstring_view(argv[1]) == L"find")
        {
            Require(atoms::Find(atoms::Scope::Global, argv[2]) != 0, "Global visible");
            Require(atoms::Find(atoms::Scope::Local, argv[2]) == 0, "Local invisible");
            return 0;
        }
        if (argc == 4 && std::wstring_view(argv[1]) == L"leak")
        {
            Require(GlobalAddAtomW(argv[2]) != 0, "Child global atom");
            Require(AddAtomW(argv[2]) != 0, "Child local atom");
            HANDLE ready = OpenEventW(EVENT_MODIFY_STATE, FALSE, argv[3]);
            Require(ready != nullptr, "Open ready event");
            SetEvent(ready);
            CloseHandle(ready);
            Sleep(INFINITE);
            return 1;
        }
        if (const int access = GlobalExperimentAccess()) return access;
        const std::wstring name = L"AtomDL.Cross." + std::to_wstring(GetCurrentProcessId()) +
            L"." + std::to_wstring(GetTickCount64());
        if (argc == 2 && std::wstring_view(argv[1]) == L"termination")
        {
            const std::wstring eventName = L"Local\\" + name;
            HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, eventName.c_str());
            Require(ready != nullptr, "Create ready");
            ChildProcess child(argv[0], L"leak " + name + L" " + eventName);
            HANDLE handles[] = {ready, child.Handle()};
            const DWORD wait = WaitForMultipleObjects(2, handles, FALSE, 10000);
            CloseHandle(ready);
            const ATOM id = GlobalFindAtomW(name.c_str());
            child.Kill();
            const ATOM survived = GlobalFindAtomW(name.c_str());
            // Release the exact single reference deliberately acquired by the child.
            if (survived) GlobalDeleteAtom(survived);
            Require(wait == WAIT_OBJECT_0 && id != 0, "Child created atom");
            Require(!GlobalFindAtomW(name.c_str()), "Experiment cleanup");
            std::cout << "global_survived_termination=" << (survived == id) << " cleanup=passed\n";
            return 0;
        }
        atoms::Atom local(atoms::Scope::Local, name.c_str());
        atoms::Atom global(atoms::Scope::Global, name.c_str());
        ChildProcess child(argv[0], L"find " + name);
        child.Wait();
        std::cout << "cross_process_global=passed local_isolated=passed\n";
        return 0;
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
