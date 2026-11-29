#include "WindowProperties.h"

namespace atoms
{
void WindowProperties::Set(HWND window, const wchar_t* name, ULONG_PTR value)
{
    // Encode scalar zero as one. Never store process-local pointers.
    for (const Entry& entry : entries)
        if (entry.window == window && Name(Scope::Global, entry.key->Id()) == name)
        {
            if (reinterpret_cast<ULONG_PTR>(GetPropW(window, entry.key->Key())) != value + 1 &&
                !SetPropW(window, entry.key->Key(), reinterpret_cast<HANDLE>(value + 1)))
                throw std::runtime_error("SetProp update");
            return;
        }
    auto key = std::make_unique<Atom>(Scope::Global, name);
    if (!SetPropW(window, key->Key(), reinterpret_cast<HANDLE>(value + 1)))
        throw std::runtime_error("SetProp");
    entries.push_back({window, std::move(key)});
}
void WindowProperties::Identify(HWND window, const wchar_t* role)
{
    auto atom = std::make_unique<Atom>(Scope::Global, role);
    Set(window, ComponentKey, atom->Id());
    roles.push_back(std::move(atom));
}
void WindowProperties::Clear()
{
    for (const Entry& entry : entries)
        if (IsWindow(entry.window))
            RemovePropW(entry.window, entry.key->Key());
    entries.clear();
    roles.clear();
}
}
