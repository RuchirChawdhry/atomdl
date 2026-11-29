#include "GlobalAccess.h"
#include "../esent/ChildProcess.h"
#include <iostream>

int wmain(int argc, wchar_t** argv)
{
    try
    {
        Require(argc == 2, "scope");
        const atoms::Scope scope = std::wstring_view(argv[1]) == L"global" ?
            atoms::Scope::Global : atoms::Scope::Local;
        if (scope == atoms::Scope::Global)
            if (const int access = GlobalExperimentAccess()) return access;
        const std::wstring name = L"AtomDL.Experiment.\u0928\u092e\u0938\u094d\u0924\u0947." +
            std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(GetTickCount64());
        Require(!atoms::Find(scope, name.c_str()), "Unique test name");
        ATOM id = 0;
        {
            atoms::Atom atom(scope, name.c_str());
            id = atom.Id();
            Require(id >= 0xc000, "String atom range");
            {
                atoms::Atom duplicate(scope, name.c_str());
                Require(duplicate.Id() == id, "Deduplication");
            }
            Require(atoms::Find(scope, name.c_str()) == id, "Reference remains");
            Require(atoms::Name(scope, id) == name, "Unicode name");
            Require(atoms::Find(scope, name.c_str()) == id, "Lookup");
            std::wstring alternate = name;
            alternate[0] = L'a';
            Require(atoms::Find(scope, alternate.c_str()) == id, "Case-insensitive lookup");
        }
        Require(!atoms::Find(scope, name.c_str()), "Deleted");
        atoms::Atom next(scope, (name + L".next").c_str());
        std::cout << "identifier_reused=" << (next.Id() == id) << " next=" << next.Id() << '\n';
        std::cout << "lifecycle=passed atom=" << id << " unicode=passed case_insensitive=passed\n";
        return 0;
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
