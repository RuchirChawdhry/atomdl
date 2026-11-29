#include <windows.h>
#include <commctrl.h>
#include <gdiplus.h>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include "../../resources/resource.h"

namespace
{
void Require(bool condition, const char* operation)
{
    if (!condition)
        throw std::runtime_error(operation);
}

struct WindowSearch
{
    DWORD processId;
    HWND window = nullptr;
};

BOOL CALLBACK FindWindowForProcess(HWND window, LPARAM parameter)
{
    WindowSearch& search = *reinterpret_cast<WindowSearch*>(parameter);
    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    if (processId != search.processId || !IsWindowVisible(window))
        return TRUE;

    wchar_t title[64]{};
    GetWindowTextW(window, title, 64);
    if (std::wstring(title) != L"AtomDL")
        return TRUE;

    search.window = window;
    return FALSE;
}

HWND FindProgress(HWND window)
{
    HWND status = FindWindowExW(window, nullptr, STATUSCLASSNAMEW, nullptr);
    return GetDlgItem(status, IDC_PROGRESS);
}

HWND WaitForWindow(DWORD processId)
{
    WindowSearch search{processId};
    for (int attempt = 0; attempt < 100; ++attempt)
    {
        EnumWindows(FindWindowForProcess, reinterpret_cast<LPARAM>(&search));
        if (search.window != nullptr && FindProgress(search.window) != nullptr)
            return search.window;
        Sleep(50);
    }
    throw std::runtime_error("AtomDL window did not appear");
}

void SendProgress(HANDLE sender, std::uint32_t value)
{
    DWORD written = 0;
    Require(WriteFile(sender, &value, sizeof(value), &written, nullptr) != FALSE &&
            written == sizeof(value), "WriteFile");
}

void WaitForProgress(HWND control, std::uint32_t value)
{
    for (int attempt = 0; attempt < 100; ++attempt)
    {
        DWORD_PTR result = 0;
        if (SendMessageTimeoutW(control, PBM_GETPOS, 0, 0, SMTO_ABORTIFHUNG,
                                100, &result) && result == value)
            return;
        Sleep(50);
    }
    throw std::runtime_error("Native progress control did not reach expected value");
}

void SaveWindow(HWND window, const std::filesystem::path& path, bool desktop = false)
{
    RECT bounds{};
    Require(GetWindowRect(window, &bounds), "GetWindowRect");
    const int width = bounds.right - bounds.left;
    const int height = bounds.bottom - bounds.top;
    Require(width > 0 && height > 0, "Invalid window dimensions");

    HDC screen = GetDC(nullptr);
    Require(screen != nullptr, "GetDC");
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, width, height);
    if (dc == nullptr || bitmap == nullptr)
    {
        if (dc != nullptr) DeleteDC(dc);
        if (bitmap != nullptr) DeleteObject(bitmap);
        ReleaseDC(nullptr, screen);
        throw std::runtime_error("CreateCompatibleBitmap");
    }

    HGDIOBJ previous = SelectObject(dc, bitmap);
    PatBlt(dc, 0, 0, width, height, BLACKNESS);
    const BOOL printed = desktop
        ? BitBlt(dc, 0, 0, width, height, screen, bounds.left, bounds.top, SRCCOPY | CAPTUREBLT)
        : PrintWindow(window, dc, 2);
    SelectObject(dc, previous);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);

    const CLSID png{0x557cf406, 0x1a04, 0x11d3,
                   {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    Gdiplus::Status saved = Gdiplus::GenericError;
    if (printed)
    {
        Gdiplus::Bitmap image(bitmap, nullptr);
        saved = image.Save(path.c_str(), &png, nullptr);
    }
    DeleteObject(bitmap);
    Require(printed != FALSE, "Capture window");
    Require(saved == Gdiplus::Ok, "Save PNG");
    std::wcout << path.wstring() << L" " << width << L"x" << height << L'\n';
}

void WaitForRows(HWND table, int count)
{
    for (int attempt = 0; attempt < 100; ++attempt)
    {
        DWORD_PTR result = 0;
        if (SendMessageTimeoutW(table, LVM_GETITEMCOUNT, 0, 0, SMTO_ABORTIFHUNG,
                                100, &result) && result == static_cast<DWORD_PTR>(count))
            return;
        Sleep(50);
    }
    throw std::runtime_error("Unexpected table row count");
}

void SelectCategory(HWND tree, int category)
{
    LRESULT item = SendMessageW(tree, TVM_GETNEXTITEM, TVGN_ROOT, 0);
    if (category != 0)
    {
        item = SendMessageW(tree, TVM_GETNEXTITEM, TVGN_CHILD, item);
        for (int i = 1; i < category; ++i)
            item = SendMessageW(tree, TVM_GETNEXTITEM, TVGN_NEXT, item);
    }
    Require(item != 0 && SendMessageW(tree, TVM_SELECTITEM, TVGN_CARET, item),
            "Select category");
}

void CaptureState(HWND window, const std::filesystem::path& dir,
                  const wchar_t* file, bool desktop = false)
{
    Sleep(300);
    SaveWindow(window, dir / file, desktop);
}

void WaitForMenu(HWND window, bool open)
{
    const DWORD thread = GetWindowThreadProcessId(window, nullptr);
    for (int attempt = 0; attempt < 100; ++attempt)
    {
        GUITHREADINFO info{sizeof(info)};
        if (GetGUIThreadInfo(thread, &info) &&
            ((info.flags & GUI_INMENUMODE) != 0) == open)
            return;
        Sleep(50);
    }
    throw std::runtime_error(open ? "Native popup did not open" : "Native popup did not close");
}

void CaptureMenu(HWND window, const std::filesystem::path& dir,
                 const wchar_t* file, wchar_t mnemonic)
{
    SetForegroundWindow(window);
    PostMessageW(window, WM_SYSCOMMAND, SC_KEYMENU, mnemonic);
    WaitForMenu(window, true);
    CaptureState(window, dir, file, true);
}

void CaptureScenario(HWND window, HANDLE sender, int scenario,
                     const std::filesystem::path& dir)
{
    HWND table = GetDlgItem(window, IDC_DOWNLOADS);
    HWND tree = GetDlgItem(window, IDC_CATEGORIES);
    HWND progress = FindProgress(window);
    const wchar_t* names[] = {
        L"01-initial.png", L"02-progress-63.png", L"03-complete.png",
        L"04-main.png", L"05-file-menu.png", L"06-download-menu.png",
        L"07-active.png", L"08-completed.png", L"09-sorted.png",
        L"10-context-menu.png", L"11-sidebar-hidden.png", L"12-resized.png",
        L"13-maximized.png", L"14-empty.png"};
    const wchar_t* file = names[scenario - 1];

    if (scenario == 2 || scenario == 3 || (scenario >= 4 && scenario <= 13))
    {
        const std::uint32_t value = scenario == 3 ? 100 : 63;
        SendProgress(sender, value);
        WaitForProgress(progress, value);
        Sleep(500);
    }

    switch (scenario)
    {
    case 5:
        CaptureMenu(window, dir, file, L'f');
        return;
    case 6:
        CaptureMenu(window, dir, file, L'd');
        return;
    case 7:
        SelectCategory(tree, 2);
        WaitForRows(table, 1);
        break;
    case 8:
        SelectCategory(tree, 4);
        WaitForRows(table, 2);
        break;
    case 9:
    case 10:
    {
        HWND header = reinterpret_cast<HWND>(SendMessageW(table, LVM_GETHEADER, 0, 0));
        Require(header != nullptr, "List header");
        if (scenario == 9)
        {
            PostMessageW(header, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(35, 8));
            PostMessageW(header, WM_LBUTTONUP, 0, MAKELPARAM(35, 8));
            break;
        }

        RECT bounds{};
        GetWindowRect(header, &bounds);
        POINT row{bounds.left + 40, bounds.bottom + 8};
        POINT client = row;
        ScreenToClient(table, &client);
        PostMessageW(table, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(client.x, client.y));
        PostMessageW(table, WM_LBUTTONUP, 0, MAKELPARAM(client.x, client.y));
        Sleep(100);
        SetForegroundWindow(window);
        PostMessageW(window, WM_CONTEXTMENU, reinterpret_cast<WPARAM>(table),
                     MAKELPARAM(row.x, row.y));
        WaitForMenu(window, true);
        CaptureState(window, dir, file, true);
        return;
    }
    case 11:
        PostMessageW(window, WM_COMMAND, ID_VIEW_CATEGORIES, 0);
        break;
    case 12:
        Require(SetWindowPos(window, nullptr, 20, 20, 760, 480,
                             SWP_NOZORDER | SWP_NOACTIVATE), "Resize window");
        break;
    case 13:
        ShowWindow(window, SW_MAXIMIZE);
        break;
    default:
        break;
    }
    CaptureState(window, dir, file);
}
}

int wmain(int argc, wchar_t** argv)
{
    if (argc != 4)
    {
        std::cerr << "Usage: captureScreenshots <AtomDL.exe> <output-directory> <scenario 1-14>\n";
        return 1;
    }

    const int scenario = _wtoi(argv[3]);
    if (scenario < 1 || scenario > 14)
        return 1;

    PROCESS_INFORMATION process{};
    HANDLE sender = INVALID_HANDLE_VALUE;
    ULONG_PTR gdiplus = 0;
    HWND window = nullptr;
    int exitCode = 1;
    try
    {
        std::filesystem::create_directories(argv[2]);
        Gdiplus::GdiplusStartupInput input;
        Require(Gdiplus::GdiplusStartup(&gdiplus, &input, nullptr) == Gdiplus::Ok,
                "GdiplusStartup");

        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        std::wstring command = L"\"" + std::wstring(argv[1]) + L"\"";
        if (scenario != 14)
            command += L" --demo";
        Require(CreateProcessW(argv[1], command.data(), nullptr, nullptr, FALSE, 0,
                               nullptr, nullptr, &startup, &process), "CreateProcessW");
        window = WaitForWindow(process.dwProcessId);

        if (scenario >= 2 && scenario <= 13)
        {
            const std::wstring slot = LR"(\\.\mailslot\AtomDL\UI-)" +
                std::to_wstring(process.dwProcessId);
            sender = CreateFileW(slot.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                 nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            Require(sender != INVALID_HANDLE_VALUE, "Open UI mailslot");
        }

        CaptureScenario(window, sender, scenario, argv[2]);
        exitCode = 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Screenshot " << scenario << ": " << error.what() << '\n';
    }

    if (sender != INVALID_HANDLE_VALUE)
        CloseHandle(sender);
    if (process.hProcess != nullptr)
    {
        if (window != nullptr)
        {
            PostMessageW(window, WM_CANCELMODE, 0, 0);
            PostMessageW(window, WM_CLOSE, 0, 0);
        }
        if (WaitForSingleObject(process.hProcess, 2000) != WAIT_OBJECT_0)
            TerminateProcess(process.hProcess, 1);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    if (gdiplus != 0)
        Gdiplus::GdiplusShutdown(gdiplus);
    return exitCode;
}
