#pragma once
#include "Atom.h"
#include <vector>
#include <memory>
#include <optional>
#include <cstdint>

namespace atoms
{
inline constexpr wchar_t ComponentKey[] = L"AtomDL.Component";
std::optional<ULONG_PTR> Read(HWND window, const wchar_t* name);
struct Component
{
    HWND window;
    DWORD process;
    ATOM roleId;
    std::wstring role;
};
std::vector<Component> Discover();
std::vector<std::wstring> Endpoints(const Component& component);

class WindowProperties final
{
public:
    bool Available() const { return available; }
    ~WindowProperties() { Clear(); }
    void Identify(HWND window, const wchar_t* role);
    void Set(HWND window, const wchar_t* name, ULONG_PTR value);
    void Clear();
private:
    struct Entry
    {
        HWND window;
        std::wstring name;
        std::unique_ptr<Atom> key;
    };
    bool available = GlobalAccessError() == ERROR_SUCCESS;
    std::vector<Entry> entries;
    std::vector<std::unique_ptr<Atom>> roles;
};
}
