#include "Atom.h"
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
        const std::wstring name = L"AtomDL.Cross." + std::to_wstring(GetCurrentProcessId()) +
            L"." + std::to_wstring(GetTickCount64());
        atoms::Atom local(atoms::Scope::Local, name.c_str());
        atoms::Atom global(atoms::Scope::Global, name.c_str());
        ChildProcess child(argv[0], L"find " + name);
        child.Wait();
        std::cout << "cross_process_global=passed local_isolated=passed\n";
        return 0;
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
