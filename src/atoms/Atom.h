#pragma once
#include <windows.h>
#include <string>
#include <stdexcept>

namespace atoms
{
enum class Scope { Local, Global };
DWORD GlobalAccessError();

inline ATOM Find(Scope scope, const wchar_t* name)
{
    return scope == Scope::Local ? FindAtomW(name) : GlobalFindAtomW(name);
}
inline std::wstring Name(Scope scope, ATOM id)
{
    wchar_t name[256]{};
    const UINT count = scope == Scope::Local ? GetAtomNameW(id, name, 256) :
        GlobalGetAtomNameW(id, name, 256);
    return std::wstring(name, count);
}

class Atom final
{
public:
    Atom(Scope scope, const wchar_t* name);
    ~Atom();
    Atom(const Atom&) = delete;
    Atom& operator=(const Atom&) = delete;
    ATOM Id() const { return id; }
    const wchar_t* Key() const { return MAKEINTATOM(id); }
private:
    Scope scope;
    ATOM id;
};
}
