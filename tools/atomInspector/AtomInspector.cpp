#include "WindowProperties.h"
#include <sstream>
#include <algorithm>

namespace
{
HWND output = nullptr, input = nullptr, refresh = nullptr, lookup = nullptr;
HFONT font = nullptr;
constexpr int RefreshId = 1, LookupId = 2;
const wchar_t* keys[] = {L"AtomDL.ProcessId", L"AtomDL.SchemaVersion", L"AtomDL.DemoMode",
    L"AtomDL.SelectedDownload", L"AtomDL.SelectionCount", L"AtomDL.ActiveCategory",
    L"AtomDL.SidebarVisible", L"AtomDL.SortColumnPlusOne", L"AtomDL.SortAscending",
    L"AtomDL.ActiveTransfers", L"AtomDL.VisibleRows", L"AtomDL.EndpointFlags"};
void Refresh()
{
    std::wostringstream text;
    text << L"AtomDL native components\r\nGlobal atoms and HWND properties (read-only)\r\n\r\n";
    const auto components = atoms::Discover();
    if (components.empty()) text << L"No live AtomDL components found.\r\n";
    for (const auto& component : components)
    {
        text << component.role << L"    ATOM 0x" << std::hex << component.roleId
            << L"    HWND 0x" << reinterpret_cast<ULONG_PTR>(component.window)
            << std::dec << L"    PID " << component.process << L"\r\n";
        if (component.role != L"AtomDL.MainFrame") continue;
        for (const wchar_t* key : keys)
            if (const auto value = atoms::Read(component.window, key))
                text << L"    " << key << L" = " << *value << L"    (atom 0x" << std::hex
                    << GlobalFindAtomW(key) << std::dec << L")\r\n";
        for (const auto& endpoint : atoms::Endpoints(component))
            text << L"    " << endpoint << L"\r\n";
        text << L"\r\n";
    }
    SetWindowTextW(output, text.str().c_str());
}
void Lookup()
{
    wchar_t value[256]{};
    GetWindowTextW(input, value, 256);
    std::wstring name(value);
    ATOM id = 0;
    if (name.starts_with(L"0x"))
    {
        try
        {
            const unsigned long number = std::stoul(name, nullptr, 16);
            if (number >= 0xc000 && number <= 0xffff) id = static_cast<ATOM>(number);
        }
        catch (...) {}
        name = atoms::Name(atoms::Scope::Global, id);
    }
    else id = GlobalFindAtomW(name.c_str());
    std::wostringstream text;
    if (id && !name.empty()) text << name << L"\r\nGlobal atom: 0x" << std::hex << id;
    else text << L"Global string atom not found.";
    SetWindowTextW(output, text.str().c_str());
}
LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM w, LPARAM l)
{
    switch (message)
    {
    case WM_CREATE:
    {
        NONCLIENTMETRICSW metrics{sizeof(metrics)};
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
        font = CreateFontIndirectW(&metrics.lfMessageFont);
        HINSTANCE instance = GetModuleHandleW(nullptr);
        input = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"AtomDL.Component",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0,0,0,0,window,nullptr,instance,nullptr);
        refresh = CreateWindowW(L"BUTTON", L"Refresh", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
            0,0,0,0,window,reinterpret_cast<HMENU>(RefreshId),instance,nullptr);
        lookup = CreateWindowW(L"BUTTON", L"Resolve", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
            0,0,0,0,window,reinterpret_cast<HMENU>(LookupId),instance,nullptr);
        output = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY |
            ES_AUTOVSCROLL | ES_AUTOHSCROLL,0,0,0,0,window,nullptr,instance,nullptr);
        for (HWND control : {input, refresh, lookup, output})
            SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        Refresh();
        return 0;
    }
    case WM_SIZE:
    {
        const int width = LOWORD(l), height = HIWORD(l);
        MoveWindow(input, 8, 8, (std::max)(100, width-200), 26, TRUE);
        MoveWindow(lookup, width-184, 8, 84, 26, TRUE);
        MoveWindow(refresh, width-92, 8, 84, 26, TRUE);
        MoveWindow(output, 8, 42, (std::max)(0,width-16), (std::max)(0,height-50), TRUE);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(w) == RefreshId) Refresh();
        if (LOWORD(w) == LookupId) Lookup();
        return 0;
    case WM_DESTROY:
        DeleteObject(font);
        PostQuitMessage(0);
        return 0;
    default: return DefWindowProcW(window, message, w, l);
    }
}
}
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show)
{
    WNDCLASSW type{};
    type.lpfnWndProc = WindowProc;
    type.hInstance = instance;
    type.lpszClassName = L"AtomDL.AtomInspector";
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    if (!RegisterClassW(&type)) return 1;
    HWND window = CreateWindowW(type.lpszClassName, L"Atom Inspector", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,920,650,nullptr,nullptr,instance,nullptr);
    if (!window) return 1;
    ShowWindow(window, show);
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return 0;
}
