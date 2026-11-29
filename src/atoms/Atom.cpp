#include "Atom.h"

namespace atoms
{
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
