#include <windows.h>
#include <commctrl.h>
#include <gdiplus.h>
#include <array>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include "../resources/resource.h"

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

HWND WaitForWindow(DWORD processId)
{
    WindowSearch search{processId};
    for (int attempt = 0; attempt < 100; ++attempt)
    {
        EnumWindows(FindWindowForProcess, reinterpret_cast<LPARAM>(&search));
        if (search.window != nullptr && GetDlgItem(search.window, 101) != nullptr)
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

struct Capture
{
    std::uint64_t progressHash;
    int width;
    int height;
};

Capture SaveWindow(HWND window, HWND progress, const std::filesystem::path& path, bool desktop = false)
{
    RECT bounds{};
    RECT bar{};
    Require(GetWindowRect(window, &bounds) && GetWindowRect(progress, &bar),
            "GetWindowRect");
    const int width = bounds.right - bounds.left;
    const int height = bounds.bottom - bounds.top;
    Require(width > 0 && height > 0, "Invalid window dimensions");

    HDC screen = GetDC(nullptr);
    Require(screen != nullptr, "GetDC");
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, width, height);
    Require(dc != nullptr && bitmap != nullptr, "CreateCompatibleBitmap");
    HGDIOBJ previous = SelectObject(dc, bitmap);
    // Seed the capture so an untouched region can be detected.
    PatBlt(dc, 0, 0, width, height, BLACKNESS);
    const BOOL printed = desktop
        ? BitBlt(dc, 0, 0, width, height, screen, bounds.left, bounds.top, SRCCOPY | CAPTUREBLT)
        : PrintWindow(window, dc, 2);
    SelectObject(dc, previous);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    Require(printed != FALSE, "PrintWindow");

    // PNG encoder supplied by Windows GDI+.
    const CLSID png{0x557cf406, 0x1a04, 0x11d3,
                   {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    std::uint64_t hash = 14695981039346656037ULL;
    {
        Gdiplus::Bitmap image(bitmap, nullptr);
        Require(image.GetLastStatus() == Gdiplus::Ok, "GDI+ bitmap");
        const int left = bar.left - bounds.left;
        const int top = bar.top - bounds.top;
        const int right = bar.right - bounds.left;
        const int bottom = bar.bottom - bounds.top;
        Require(left >= 0 && top >= 0 && right <= width && bottom <= height &&
                right > left && bottom > top, "Progress bounds");
        bool nonBlack = false;
        for (int y = top; y < bottom; ++y)
        {
            for (int x = left; x < right; ++x)
            {
                Gdiplus::Color color;
                Require(image.GetPixel(x, y, &color) == Gdiplus::Ok, "GetPixel");
                const std::uint32_t rgb = color.GetValue() & 0xffffff;
                nonBlack = nonBlack || rgb != 0;
                hash = (hash ^ rgb) * 1099511628211ULL;
            }
        }
        Require(nonBlack, "Progress region was not rendered");
        Require(image.Save(path.c_str(), &png, nullptr) == Gdiplus::Ok, "Save PNG");
    }
    DeleteObject(bitmap);
    return {hash, width, height};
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

void CaptureState(HWND window, HWND progress, const std::filesystem::path& dir,
                  const wchar_t* file, bool desktop = false)
{
    Sleep(300);
    const Capture capture = SaveWindow(window, progress, dir / file, desktop);
    std::wcout << file << L" " << capture.width << L"x" << capture.height << L'\n';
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

void CaptureMenu(HWND window, HWND progress, const std::filesystem::path& dir,
                 const wchar_t* file, wchar_t mnemonic)
{
    SetForegroundWindow(window);
    PostMessageW(window, WM_SYSCOMMAND, SC_KEYMENU, mnemonic);
    WaitForMenu(window, true);
    CaptureState(window, progress, dir, file, true);
    PostMessageW(window, WM_CANCELMODE, 0, 0);
    WaitForMenu(window, false);
}

void CaptureInterface(HWND window, HWND progress, const std::filesystem::path& dir)
{
    HWND table = GetDlgItem(window, IDC_DOWNLOADS);
    HWND tree = GetDlgItem(window, IDC_CATEGORIES);
    WaitForRows(table, 7);
    CaptureState(window, progress, dir, L"04-main.png");

    CaptureMenu(window, progress, dir, L"05-file-menu.png", L'f');
    CaptureMenu(window, progress, dir, L"06-download-menu.png", L'd');

    SelectCategory(tree, 2);
    WaitForRows(table, 1);
    CaptureState(window, progress, dir, L"07-active.png");
    SelectCategory(tree, 4);
    WaitForRows(table, 2);
    CaptureState(window, progress, dir, L"08-completed.png");
    SelectCategory(tree, 0);
    WaitForRows(table, 7);

    HWND header = reinterpret_cast<HWND>(SendMessageW(table, LVM_GETHEADER, 0, 0));
    Require(header != nullptr, "List header");
    PostMessageW(header, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(35, 8));
    PostMessageW(header, WM_LBUTTONUP, 0, MAKELPARAM(35, 8));
    CaptureState(window, progress, dir, L"09-sorted.png");

    RECT headerBounds{};
    GetWindowRect(header, &headerBounds);
    POINT row{headerBounds.left + 40, headerBounds.bottom + 8};
    POINT client = row;
    ScreenToClient(table, &client);
    PostMessageW(table, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(client.x, client.y));
    PostMessageW(table, WM_LBUTTONUP, 0, MAKELPARAM(client.x, client.y));
    Sleep(100);
    Require(SendMessageW(table, LVM_GETSELECTEDCOUNT, 0, 0) != 0, "Select table row");
    SetForegroundWindow(window);
    PostMessageW(window, WM_CONTEXTMENU, reinterpret_cast<WPARAM>(table), MAKELPARAM(row.x, row.y));
    WaitForMenu(window, true);
    CaptureState(window, progress, dir, L"10-context-menu.png", true);
    PostMessageW(window, WM_CANCELMODE, 0, 0);
    WaitForMenu(window, false);

    PostMessageW(window, WM_COMMAND, ID_VIEW_CATEGORIES, 0);
    Sleep(100);
    Require(!IsWindowVisible(tree), "Hide sidebar");
    CaptureState(window, progress, dir, L"11-sidebar-hidden.png");
    PostMessageW(window, WM_COMMAND, ID_VIEW_CATEGORIES, 0);
    Sleep(100);
    Require(IsWindowVisible(tree), "Restore sidebar");

    Require(SetWindowPos(window, nullptr, 20, 20, 760, 480, SWP_NOZORDER | SWP_NOACTIVATE),
            "Resize window");
    CaptureState(window, progress, dir, L"12-resized.png");
    ShowWindow(window, SW_MAXIMIZE);
    CaptureState(window, progress, dir, L"13-maximized.png");
    ShowWindow(window, SW_RESTORE);
}
}

int wmain(int argc, wchar_t** argv)
{
    if (argc != 3)
    {
        std::cerr << "Usage: captureScreenshots <AtomDL.exe> <output-directory>\n";
        return 1;
    }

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
        std::wstring command = L"\"" + std::wstring(argv[1]) + L"\" --demo";
        Require(CreateProcessW(argv[1], command.data(), nullptr, nullptr, FALSE, 0,
                               nullptr, nullptr, &startup, &process) != FALSE,
                "CreateProcessW");
        window = WaitForWindow(process.dwProcessId);
        HWND progress = GetDlgItem(window, 101);
        const std::wstring slot = LR"(\\.\mailslot\AtomDL\UI-)" +
            std::to_wstring(process.dwProcessId);
        sender = CreateFileW(slot.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                             nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        Require(sender != INVALID_HANDLE_VALUE, "Open UI mailslot");

        constexpr std::array<std::uint32_t, 3> values{0, 63, 100};
        constexpr std::array<const wchar_t*, 3> names{
            L"01-initial.png", L"02-progress-63.png", L"03-complete.png"};
        std::vector<std::uint64_t> hashes;
        for (std::size_t index = 0; index < values.size(); ++index)
        {
            if (index != 0)
                SendProgress(sender, values[index]);
            WaitForProgress(progress, values[index]);

            // Allow native progress animation to finish before capture.
            Sleep(500);
            const std::filesystem::path path = std::filesystem::path(argv[2]) / names[index];
            const Capture capture = SaveWindow(window, progress, path);
            for (const std::uint64_t hash : hashes)
                Require(hash != capture.progressHash, "Progress image did not change");
            hashes.push_back(capture.progressHash);
            if (values[index] == 63)
                CaptureInterface(window, progress, std::filesystem::path(argv[2]));
            std::wcout << path.wstring() << L" " << capture.width << L"x"
                       << capture.height << L" progress=" << values[index]
                       << L" pixel_hash=" << capture.progressHash << L'\n';
        }
        // Close the demo process, then capture ordinary empty startup.
        CloseHandle(sender);
        sender = INVALID_HANDLE_VALUE;
        PostMessageW(window, WM_CLOSE, 0, 0);
        Require(WaitForSingleObject(process.hProcess, 5000) == WAIT_OBJECT_0, "Close demo");
        DWORD demoExit = 1;
        Require(GetExitCodeProcess(process.hProcess, &demoExit) && demoExit == 0, "Demo exit");
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        process = PROCESS_INFORMATION{};
        window = nullptr;
        Require(CreateProcessW(argv[1], nullptr, nullptr, nullptr, FALSE, 0,
                               nullptr, nullptr, &startup, &process), "Start empty application");
        window = WaitForWindow(process.dwProcessId);
        progress = GetDlgItem(window, IDC_PROGRESS);
        WaitForRows(GetDlgItem(window, IDC_DOWNLOADS), 0);
        CaptureState(window, progress, std::filesystem::path(argv[2]), L"14-empty.png");
        exitCode = 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << " (Win32: " << GetLastError() << ")\n";
    }

    if (sender != INVALID_HANDLE_VALUE)
        CloseHandle(sender);
    if (process.hProcess != nullptr)
    {
        if (window != nullptr)
            PostMessageW(window, WM_CLOSE, 0, 0);
        if (WaitForSingleObject(process.hProcess, 5000) != WAIT_OBJECT_0)
        {
            TerminateProcess(process.hProcess, 1);
            exitCode = 1;
        }
        else
        {
            DWORD result = 1;
            if (!GetExitCodeProcess(process.hProcess, &result) || result != 0)
                exitCode = 1;
        }
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    if (gdiplus != 0)
        Gdiplus::GdiplusShutdown(gdiplus);
    return exitCode;
}
