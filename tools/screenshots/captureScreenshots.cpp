#include "../fixtures/HttpServer.h"
#include <windows.h>
#include <commctrl.h>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include "../../resources/resource.h"
#include "DownloadStore.h"
#include "BitsWorker.h"
#include "BitsJob.h"
#include "WindowProperties.h"
#include <memory>

namespace
{
void Require(bool condition, const char* operation)
{
    if (!condition)
        throw std::runtime_error(operation);
}

// Locate the native progress control by its resource ID, regardless of
// whether its parent is CStatusBar, CMFCStatusBar, or another MFC pane.
BOOL CALLBACK FindProgressControl(HWND child, LPARAM parameter)
{
    if (GetDlgCtrlID(child) != IDC_PROGRESS)
        return TRUE;
    wchar_t name[64]{};
    GetClassNameW(child, name, _countof(name));
    if (lstrcmpiW(name, PROGRESS_CLASSW) != 0)
        return TRUE;
    *reinterpret_cast<HWND*>(parameter) = child;
    return FALSE;
}

HWND FindProgress(HWND window)
{
    HWND progress = nullptr;
    EnumChildWindows(window, FindProgressControl, reinterpret_cast<LPARAM>(&progress));
    return progress;
}

struct WindowSearch
{
    DWORD processId;
    HWND window = nullptr;
    // Null title selects the main frame by stable native control IDs.
    const wchar_t* title = nullptr;
};

BOOL CALLBACK FindWindowForProcess(HWND window, LPARAM parameter)
{
    WindowSearch& search = *reinterpret_cast<WindowSearch*>(parameter);
    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    if (processId != search.processId || !IsWindowVisible(window))
        return TRUE;

    if (search.title)
    {
        wchar_t title[64]{};
        GetWindowTextW(window, title, _countof(title));
        if (lstrcmpW(title, search.title) != 0)
            return TRUE;
    }
    else if (!GetDlgItem(window, IDC_DOWNLOADS) || !GetDlgItem(window, IDC_CATEGORIES))
        return TRUE;

    search.window = window;
    return FALSE;
}

HWND WaitForWindow(const PROCESS_INFORMATION& process)
{
    for (int attempt = 0; attempt < 100; ++attempt)
    {
        WindowSearch search{process.dwProcessId};
        EnumWindows(FindWindowForProcess, reinterpret_cast<LPARAM>(&search));
        if (search.window)
        {
            Require(FindProgress(search.window) != nullptr, "AtomDL frame found; native progress control missing");
            return search.window;
        }
        if (WaitForSingleObject(process.hProcess, 50) == WAIT_OBJECT_0)
        {
            DWORD code = 0;
            GetExitCodeProcess(process.hProcess, &code);
            throw std::runtime_error("AtomDL exited before displaying its frame: " + std::to_string(code));
        }
    }
    throw std::runtime_error("AtomDL main frame with download list and categories did not appear");
}

HWND WaitForDialog(DWORD processId, const wchar_t* title = L"Add URL")
{
    WindowSearch search{processId, nullptr, title};
    for (int attempt = 0; attempt < 100; ++attempt)
    {
        EnumWindows(FindWindowForProcess, reinterpret_cast<LPARAM>(&search));
        if (search.window)
            return search.window;
        Sleep(50);
    }
    throw std::runtime_error("Native dialog did not appear");
}

void SeedCatalog(const std::filesystem::path& root, bool populated)
{
    EsentDatabase database(DatabasePaths::Create(root));
    if (populated)
    {
        storage::DownloadStore store(database);
        const wchar_t* filenames[] = {L"windows-sdk.iso", L"archive.zip", L"setup.exe",
            L"documentation.pdf", L"tools.zip", L"image.iso", L"sample.bin"};
        const std::int64_t sizes[] = {2400000000LL, 128000000, 64000000,
            12000000, 32000000, 800000000, 4000000};
        const DownloadStatus statuses[] = {DownloadStatus::Queued, DownloadStatus::Completed,
            DownloadStatus::Queued, DownloadStatus::Completed, DownloadStatus::Paused,
            DownloadStatus::Failed, DownloadStatus::Cancelled};
        for (int i = 0; i < 7; ++i)
        {
            storage::DownloadRecord record;
            record.filename = filenames[i];
            record.url = L"https://example.com/" + record.filename;
            record.totalBytes = sizes[i];
            record.status = statuses[i];
            record.downloadedBytes = record.status == DownloadStatus::Completed ? sizes[i] :
                record.status == DownloadStatus::Paused ? sizes[i] / 4 : 0;
            record.dateAdded = 134405280000000000LL + i * 600000000LL;
            record.dateModified = record.dateAdded;
            store.Insert(record);
        }
    }
    database.Close();
}

storage::DownloadRecord SeedBits(const std::filesystem::path& root, HttpServer& server, bool fail)
{
    EsentDatabase database(DatabasePaths::Create(root));
    storage::DownloadRecord record;
    record.filename = fail ? L"missing.bin" : L"windows-sdk.bin";
    record.url = server.Url(fail ? L"/missing" : L"/payload.bin");
    record.destinationPath = (root / record.filename).wstring();
    record.dateAdded = 134405280000000000LL;
    record.dateModified = record.dateAdded;
    {
        storage::DownloadStore store(database);
        record.id = store.Insert(record);
    }
    database.Close();
    return record;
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

// WinApp owns screen capture and PNG encoding. Keep this utility limited to
// launching the application, preparing scenarios and verifying native state.
void SaveWindow(HWND window, const std::filesystem::path& path, bool includePopups)
{
    const std::wstring output = std::filesystem::absolute(path).wstring();
    const std::wstring hwnd = std::to_wstring(reinterpret_cast<ULONG_PTR>(window));
    wchar_t executable[32768]{};
    const DWORD length = GetEnvironmentVariableW(L"ATOMDL_WINAPP", executable, _countof(executable));
    Require(length > 0 && length < _countof(executable), "Set ATOMDL_WINAPP to the installed winapp.exe");
    std::wstring command = L"\"" + std::wstring(executable) +
        L"\" ui screenshot -w " + hwnd + (includePopups ? L" --capture-screen" : L"") +
        L" --output \"" + output + L"\" --json";
    std::wcout << command << std::endl;
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    Require(CreateProcessW(executable, command.data(), nullptr, nullptr, FALSE,
        CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process), "Launch WinApp CLI");
    const DWORD result = WaitForSingleObject(process.hProcess, 25000);
    if (result == WAIT_TIMEOUT)
    {
        TerminateProcess(process.hProcess, 1);
        WaitForSingleObject(process.hProcess, INFINITE);
    }
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    Require(result == WAIT_OBJECT_0 && code == 0, "WinApp screenshot failed");
    Require(std::filesystem::is_regular_file(output) && std::filesystem::file_size(output) > 0,
        "WinApp did not write PNG");
    std::wcout << L"WinApp: " << output << L'\n';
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
                  const wchar_t* file, bool includePopups = false)
{
    Sleep(300);
    SaveWindow(window, dir / file, includePopups);
}

BOOL CALLBACK FindMfcPopup(HWND window, LPARAM parameter)
{
    if (IsWindowVisible(window) && (GetWindowLongPtrW(window, GWL_STYLE) & WS_POPUP) &&
        (GetClassLongPtrW(window, GCL_STYLE) & CS_SAVEBITS))
    {
        *reinterpret_cast<bool*>(parameter) = true;
        return FALSE;
    }
    return TRUE;
}

void WaitForMenu(HWND window, bool open)
{
    const DWORD thread = GetWindowThreadProcessId(window, nullptr);
    for (int attempt = 0; attempt < 100; ++attempt)
    {
        GUITHREADINFO info{sizeof(info)};
        bool mfcPopup = false;
        EnumThreadWindows(thread, FindMfcPopup, reinterpret_cast<LPARAM>(&mfcPopup));
        const bool nativePopup = GetGUIThreadInfo(thread, &info) &&
            (info.flags & GUI_INMENUMODE) != 0;
        if ((nativePopup || mfcPopup) == open)
            return;
        Sleep(50);
    }
    throw std::runtime_error(open ? "Menu popup did not open" : "Menu popup did not close");
}

void CaptureMenu(HWND window, const std::filesystem::path& dir,
                 const wchar_t* file, wchar_t mnemonic)
{
    // CMFCMenuBar handles accelerators through its normal MFC message pump,
    // rather than the Win32 nonclient WM_SYSCOMMAND menu path.
    SetForegroundWindow(window);
    const WORD key = static_cast<WORD>(std::towupper(mnemonic));
    INPUT keys[4]{};
    for (INPUT& input : keys) input.type = INPUT_KEYBOARD;
    keys[0].ki.wVk = VK_MENU;
    keys[1].ki.wVk = key;
    keys[2].ki.wVk = key;
    keys[2].ki.dwFlags = KEYEVENTF_KEYUP;
    keys[3].ki.wVk = VK_MENU;
    keys[3].ki.dwFlags = KEYEVENTF_KEYUP;
    Require(SendInput(_countof(keys), keys, sizeof(INPUT)) == _countof(keys), "Activate MFC menu");
    WaitForMenu(window, true);
    CaptureState(window, dir, file, true);
}

class RemoteRow final
{
public:
    RemoteRow(HANDLE process, HWND list) : process(process), list(list)
    {
        memory = VirtualAllocEx(process, nullptr, sizeof(LVITEMW) + 2048,
            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        Require(memory != nullptr, "Remote list buffer");
    }
    ~RemoteRow() { VirtualFreeEx(process, memory, 0, MEM_RELEASE); }
    std::wstring Text(int column)
    {
        LVITEMW item{};
        item.iSubItem = column;
        item.cchTextMax = 1024;
        item.pszText = reinterpret_cast<wchar_t*>(static_cast<std::byte*>(memory) + sizeof(LVITEMW));
        Require(WriteProcessMemory(process, memory, &item, sizeof(item), nullptr), "Write native item");
        DWORD_PTR result = 0;
        Require(SendMessageTimeoutW(list, LVM_GETITEMTEXTW, 0, reinterpret_cast<LPARAM>(memory),
            SMTO_ABORTIFHUNG, 1000, &result), "Read native item");
        wchar_t text[1024]{};
        Require(ReadProcessMemory(process, item.pszText, text, sizeof(text), nullptr), "Read native text");
        return std::wstring(text, static_cast<std::size_t>(result));
    }
    void Wait(const wchar_t* state)
    {
        for (int attempt = 0; attempt < 200; ++attempt)
        {
            if (Text(6) == state) return;
            Sleep(50);
        }
        throw std::runtime_error("Native BITS state did not appear");
    }
    void Select()
    {
        LVITEMW item{};
        item.state = LVIS_SELECTED | LVIS_FOCUSED;
        item.stateMask = LVIS_SELECTED | LVIS_FOCUSED;
        Require(WriteProcessMemory(process, memory, &item, sizeof(item), nullptr), "Write selection");
        Require(SendMessageW(list, LVM_SETITEMSTATE, 0, reinterpret_cast<LPARAM>(memory)), "Select row");
    }
private:
    HANDLE process;
    HWND list;
    void* memory = nullptr;
};

void CaptureBits(HWND window, HANDLE process, int scenario, const std::filesystem::path& dir,
                 const storage::DownloadRecord& record)
{
    const wchar_t* names[] = {L"20-bits-downloading.png", L"21-bits-paused.png",
        L"22-bits-completed.png", L"23-bits-failed.png", L"24-bits-properties.png",
        L"25-bits-cancelled.png"};
    const wchar_t* file = names[scenario - 20];
    HWND table = GetDlgItem(window, IDC_DOWNLOADS);
    WaitForRows(table, 1);
    RemoteRow row(process, table);
    const std::wstring slot = LR"(\\.\mailslot\AtomDL\Storage-)" + std::to_wstring(GetProcessId(process));
    ipc::StorageCommand command;
    command.operation = ipc::StorageOp::StartBits;
    command.record = record;
    ipc::Send(slot.c_str(), ipc::Encode(command));
    if (scenario == 22)
        row.Wait(L"Completed");
    else if (scenario == 23)
        row.Wait(L"Failed");
    else
    {
        row.Wait(L"Downloading");
        for (int attempt = 0; attempt < 100 && (row.Text(3) == L"--" || row.Text(3) == L"0%"); ++attempt)
            Sleep(50);
        row.Select();
        if (scenario == 21 || scenario == 24)
        {
            command.operation = ipc::StorageOp::SuspendBits;
            command.id = record.id;
            ipc::Send(slot.c_str(), ipc::Encode(command));
            row.Wait(L"Paused");
        }
        if (scenario == 25)
        {
            command.operation = ipc::StorageOp::CancelBits;
            command.id = record.id;
            ipc::Send(slot.c_str(), ipc::Encode(command));
            row.Wait(L"Cancelled");
        }
        if (scenario == 24)
        {
            PostMessageW(window, WM_COMMAND, ID_DOWNLOAD_PROPERTIES, 0);
            HWND dialog = WaitForDialog(GetProcessId(process), L"Download properties");
            CaptureState(dialog, dir, file);
            PostMessageW(dialog, WM_COMMAND, IDOK, 0);
            return;
        }
    }
    CaptureState(window, dir, file);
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
        L"13-maximized.png", L"14-empty.png", L"15-catalog.png",
        L"16-catalog-completed.png", L"17-add-url-dialog.png",
        L"18-catalog-size-sorted.png", L"19-catalog-added.png"};
    const wchar_t* file = names[scenario - 1];

    if (scenario == 2 || scenario == 3 || (scenario >= 4 && scenario <= 13))
    {
        const std::uint32_t value = scenario == 3 ? 100 : 63;
        SendProgress(sender, value);
        WaitForProgress(progress, value);
        Sleep(500);
    }

    if (scenario >= 14)
        WaitForRows(table, scenario == 14 ? 0 : 7);

    switch (scenario)
    {
    case 16:
        SelectCategory(tree, 4);
        WaitForRows(table, 2);
        break;
    case 17:
    case 19:
    {
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        PostMessageW(window, WM_COMMAND, ID_ADD_URL, 0);
        HWND dialog = WaitForDialog(pid);
        SendMessageW(GetDlgItem(dialog, IDC_URL_EDIT), WM_SETTEXT, 0,
                     reinterpret_cast<LPARAM>(L"https://example.com/new-download.zip"));
        if (scenario == 17)
        {
            CaptureState(dialog, dir, file);
            PostMessageW(dialog, WM_COMMAND, IDCANCEL, 0);
            return;
        }
        PostMessageW(dialog, WM_COMMAND, IDOK, 0);
        WaitForRows(table, 8);
        break;
    }
    case 18:
    {
        HWND header = reinterpret_cast<HWND>(SendMessageW(table, LVM_GETHEADER, 0, 0));
        Require(header != nullptr, "List header");
        Require(SendMessageW(header, HDM_GETITEMCOUNT, 0, 0) >= 2, "Size header");
        // Column widths are native pixels; Size follows Filename.
        const int x = static_cast<int>(SendMessageW(table, LVM_GETCOLUMNWIDTH, 0, 0)) + 20;
        PostMessageW(header, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, 8));
        PostMessageW(header, WM_LBUTTONUP, 0, MAKELPARAM(x, 8));
        Sleep(500);
        break;
    }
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
        std::cerr << "Usage: captureScreenshots <AtomDL.exe> <output-directory> <scenario 1-27>\n";
        return 1;
    }

    const int scenario = _wtoi(argv[3]);
    if (scenario < 1 || scenario > 27)
        return 1;

    PROCESS_INFORMATION process{};
    PROCESS_INFORMATION inspector{};
    HWND inspectorWindow = nullptr;
    HANDLE sender = INVALID_HANDLE_VALUE;
    HWND window = nullptr;
    int exitCode = 1;
    std::filesystem::path catalogRoot;
    std::unique_ptr<HttpServer> server;
    storage::DownloadRecord bitsRecord;
    try
    {
        std::filesystem::create_directories(argv[2]);

        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        std::wstring command = L"\"" + std::wstring(argv[1]) + L"\"";
        if (scenario < 14)
            command += L" --demo";
        else
        {
            catalogRoot = std::filesystem::temp_directory_path() /
                (L"AtomDL-screenshot-" + std::to_wstring(GetCurrentProcessId()) +
                 L"-" + std::to_wstring(GetTickCount64()));
            if (scenario >= 20 && scenario <= 25)
            {
                server = std::make_unique<HttpServer>(16 * 1024 * 1024, scenario == 22 ? 0 : 25);
                bitsRecord = SeedBits(catalogRoot, *server, scenario == 23);
            }
            else
                SeedCatalog(catalogRoot, scenario != 14);
            command += L" --catalog-path \"" + catalogRoot.wstring() + L"\"";
        }
        Require(CreateProcessW(argv[1], command.data(), nullptr, nullptr, FALSE, 0,
                               nullptr, nullptr, &startup, &process), "CreateProcessW");
        window = WaitForWindow(process);

        if (scenario >= 2 && scenario <= 13)
        {
            const std::wstring slot = LR"(\\.\mailslot\AtomDL\UI-)" +
                std::to_wstring(process.dwProcessId);
            sender = CreateFileW(slot.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                 nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            Require(sender != INVALID_HANDLE_VALUE, "Open UI mailslot");
        }

        if (scenario == 26 || scenario == 27)
        {
            WaitForRows(GetDlgItem(window, IDC_DOWNLOADS), 7);
            const auto components = atoms::Discover();
            if (scenario == 26) Require(std::any_of(components.begin(), components.end(), [&process](const atoms::Component& item) {
                return item.process == process.dwProcessId && item.role == L"AtomDL.MainFrame";
            }), "Global atom discovery unavailable; do not capture an empty inspector as success");
            const std::filesystem::path executable = std::filesystem::path(argv[1]).parent_path() / (scenario == 26 ? L"AtomInspector.exe" : L"TransferInspector.exe");
            std::wstring arguments = L"\"" + executable.wstring() + L"\"";
            Require(CreateProcessW(executable.c_str(), arguments.data(), nullptr, nullptr, FALSE, 0,
                nullptr, nullptr, &startup, &inspector), "Launch Atom Inspector");
            inspectorWindow = WaitForDialog(inspector.dwProcessId, scenario == 26 ? L"Atom Inspector" : L"Transfer Engine Inspector");
            CaptureState(inspectorWindow, argv[2], scenario == 26 ? L"26-atom-inspector.png" : L"27-transfer-inspector.png");
        }
        else if (scenario >= 20)
            CaptureBits(window, process.hProcess, scenario, argv[2], bitsRecord);
        else
            CaptureScenario(window, sender, scenario, argv[2]);
        exitCode = 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Screenshot " << scenario << ": " << error.what() << '\n';
    }

    if (inspector.hProcess)
    {
        if (inspectorWindow) PostMessageW(inspectorWindow, WM_CLOSE, 0, 0);
        if (WaitForSingleObject(inspector.hProcess, 3000) != WAIT_OBJECT_0)
            TerminateProcess(inspector.hProcess, 1);
        CloseHandle(inspector.hThread);
        CloseHandle(inspector.hProcess);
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
        if (WaitForSingleObject(process.hProcess, 4000) != WAIT_OBJECT_0)
        {
            TerminateProcess(process.hProcess, 1);
            WaitForSingleObject(process.hProcess, 2000);
        }
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    if (server)
    {
        try
        {
            bits::Manager manager;
            const std::wstring name = L"AtomDL " + bits::CatalogScope(catalogRoot) + L" " + std::to_wstring(bitsRecord.id);
            for (bits::Job& job : bits::Job::Enumerate(manager))
                if (job.Name() == name) job.Cancel();
        }
        catch (const std::exception& error) { std::cerr << "BITS screenshot cleanup: " << error.what() << '\\n'; }
        server.reset();
    }
    if (!catalogRoot.empty())
    {
        std::error_code error;
        std::filesystem::remove_all(catalogRoot, error);
    }
    return exitCode;
}
