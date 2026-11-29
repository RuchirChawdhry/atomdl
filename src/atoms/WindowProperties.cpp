#include "WindowProperties.h"

namespace atoms
{
void WindowProperties::Set(HWND window, const wchar_t* name, ULONG_PTR value)
{
    // Encode scalar zero as one. Never store process-local pointers.
    for (const Entry& entry : entries)
        if (entry.window == window && entry.name == name)
        {
            if (reinterpret_cast<ULONG_PTR>(GetPropW(window, entry.key->Key())) != value + 1 &&
                !SetPropW(window, entry.key->Key(), reinterpret_cast<HANDLE>(value + 1)))
                throw std::runtime_error("SetProp update");
            return;
        }
    auto key = std::make_unique<Atom>(Scope::Global, name);
    if (!SetPropW(window, key->Key(), reinterpret_cast<HANDLE>(value + 1)))
        throw std::runtime_error("SetProp");
    entries.push_back({window, name, std::move(key)});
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

std::optional<ULONG_PTR> Read(HWND window, const wchar_t* name)
{
    const ATOM key = GlobalFindAtomW(name);
    if (!key) return std::nullopt;
    const ULONG_PTR value = reinterpret_cast<ULONG_PTR>(GetPropW(window, MAKEINTATOM(key)));
    if (!value) return std::nullopt;
    return value - 1;
}
namespace
{
BOOL CALLBACK Collect(HWND window, LPARAM parameter)
{
    auto& components = *reinterpret_cast<std::vector<Component>*>(parameter);
    const auto value = Read(window, ComponentKey);
    if (!value || *value < 0xc000 || *value > 0xffff) return TRUE;
    const ATOM role = static_cast<ATOM>(*value);
    const std::wstring name = Name(Scope::Global, role);
    if (!name.starts_with(L"AtomDL.")) return TRUE;
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    components.push_back({window, process, role, name});
    return TRUE;
}
BOOL CALLBACK CollectTop(HWND window, LPARAM parameter)
{
    Collect(window, parameter);
    EnumChildWindows(window, Collect, parameter);
    return TRUE;
}
}
std::vector<Component> Discover()
{
    std::vector<Component> components;
    EnumWindows(CollectTop, reinterpret_cast<LPARAM>(&components));
    return components;
}
}
