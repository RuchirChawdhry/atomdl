#include "Atom.h"

namespace atoms
{
DWORD GlobalAccessError()
{
    const std::wstring name = L"AtomDL.AccessProbe." + std::to_wstring(GetCurrentProcessId());
    const ATOM probe = GlobalAddAtomW(name.c_str());
    if (!probe) return GetLastError();
    GlobalDeleteAtom(probe);
    return ERROR_SUCCESS;
}
Atom::Atom(Scope scope, const wchar_t* name) : scope(scope),
    id(scope == Scope::Local ? AddAtomW(name) : GlobalAddAtomW(name))
{
    if (!id) throw std::runtime_error("AddAtom failed: " + std::to_string(GetLastError()));
}
Atom::~Atom()
{
    if (scope == Scope::Local) DeleteAtom(id);
    else GlobalDeleteAtom(id);
}
}
