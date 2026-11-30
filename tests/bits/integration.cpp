#include "HttpServer.h"
#include "DownloadStore.h"
#include "BitsWorker.h"
#include "BitsTest.h"
#include <uiautomation.h>
#include <oleauto.h>
#include "../esent/ChildProcess.h"
#include "../esent/TestDirectory.h"
#include "../../src/ipc/StorageProtocol.h"
#include "../../resources/resource.h"
#include <commctrl.h>
#include <iostream>

namespace
{
struct Search
{
    DWORD pid;
    const wchar_t* title;
    HWND window = nullptr;
};

BOOL CALLBACK FindWindowForProcess(HWND window, LPARAM data)
{
    Search& search = *reinterpret_cast<Search*>(data);
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    wchar_t title[128]{};
    GetWindowTextW(window, title, 128);
    if (pid == search.pid && IsWindowVisible(window) && std::wstring_view(title) == search.title)
    {
        search.window = window;
        return FALSE;
    }
    return TRUE;
}

HWND Find(DWORD pid, const wchar_t* title)
{
    for (int attempt = 0; attempt < 1000; ++attempt)
    {
        Search search{pid, title};
        EnumWindows(FindWindowForProcess, reinterpret_cast<LPARAM>(&search));
        if (search.window)
            return search.window;
        Sleep(25);
    }
    throw std::runtime_error("Expected window did not appear");
}

class RemoteList final
{
public:
    RemoteList(HANDLE process, HWND list) : process(process), list(list)
    {
        memory = VirtualAllocEx(process, nullptr, sizeof(LVITEMW) + 2048, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        Require(memory != nullptr, "Allocate remote list buffer");
    }
    ~RemoteList() { VirtualFreeEx(process, memory, 0, MEM_RELEASE); }

    std::wstring Text(int row, int column)
    {
        LVITEMW item{};
        item.iSubItem = column;
        item.cchTextMax = 1024;
        item.pszText = reinterpret_cast<wchar_t*>(static_cast<std::byte*>(memory) + sizeof(LVITEMW));
        Require(WriteProcessMemory(process, memory, &item, sizeof(item), nullptr) != FALSE, "Write remote list item");
        DWORD_PTR result = 0;
        Require(SendMessageTimeoutW(list, LVM_GETITEMTEXTW, row, reinterpret_cast<LPARAM>(memory),
                    SMTO_ABORTIFHUNG, 1000, &result) != 0, "Read native list text");
        wchar_t text[1024]{};
        Require(ReadProcessMemory(process, item.pszText, text, sizeof(text), nullptr) != FALSE, "Read remote list buffer");
        return std::wstring(text, static_cast<std::size_t>(result));
    }

    void Wait(int count, int row = 0, int column = 0, const wchar_t* expected = L"")
    {
        for (int attempt = 0; attempt < 1000; ++attempt)
        {
            DWORD_PTR result = 0;
            if (SendMessageTimeoutW(list, LVM_GETITEMCOUNT, 0, 0, SMTO_ABORTIFHUNG, 100, &result) &&
                result == static_cast<DWORD_PTR>(count) && (count == 0 || Text(row, column) == expected))
                return;
            Sleep(25);
        }
        throw std::runtime_error("Native list did not reach expected state");
    }

    void Select(int row)
    {
        LVITEMW item{};
        item.stateMask = LVIS_SELECTED;
        item.state = LVIS_SELECTED;
        Require(WriteProcessMemory(process, memory, &item, sizeof(item), nullptr) != FALSE, "Write selection");
        Require(SendMessageW(list, LVM_SETITEMSTATE, row, reinterpret_cast<LPARAM>(memory)) != 0, "Select row");
    }

private:
    HANDLE process;
    HWND list;
    void* memory = nullptr;
};

void Send(DWORD pid, const ipc::StorageCommand& command)
{
    const std::wstring slot = LR"(\\.\mailslot\AtomDL\Storage-)" + std::to_wstring(pid);
    ipc::Send(slot.c_str(), ipc::Encode(command));
}
}

void Save(HWND dialog)
{
    bits::Check(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "Initialize automation");
    {
        Microsoft::WRL::ComPtr<IUIAutomation> automation;
        bits::Check(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(automation.GetAddressOf())), "Create UI Automation");
        Microsoft::WRL::ComPtr<IUIAutomationElement> root, button;
        bits::Check(automation->ElementFromHandle(dialog, root.GetAddressOf()), "Save dialog element");
        VARIANT name{};
        name.vt = VT_BSTR;
        name.bstrVal = SysAllocString(L"Save");
        Microsoft::WRL::ComPtr<IUIAutomationCondition> condition;
        const HRESULT result = automation->CreatePropertyCondition(UIA_NamePropertyId, name,
            condition.GetAddressOf());
        VariantClear(&name);
        bits::Check(result, "Save button condition");
        bits::Check(root->FindFirst(TreeScope_Descendants, condition.Get(), button.GetAddressOf()), "Find Save");
        Require(button.Get() != nullptr, "Save button");
        Microsoft::WRL::ComPtr<IUIAutomationInvokePattern> invoke;
        bits::Check(button->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(invoke.GetAddressOf())), "Save invoke pattern");
        bits::Check(invoke->Invoke(), "Invoke Save");
    }
    CoUninitialize();
}

int wmain(int argc, wchar_t** argv)
{
    try
    {
        Require(argc == 2 || argc == 3, "AtomDL executable required");
        const bool segmented = argc == 3 && std::wstring_view(argv[2]) == L"segmented";
        const bool winhttp = segmented || (argc == 3 && std::wstring_view(argv[2]) == L"winhttp");
        HttpServer server(16 * 1024 * 1024, 20);
        const TestDirectory directory(L"bits-gui");
        const std::filesystem::path root = directory.path / L"db";
        const std::wstring arguments = L"--catalog-path \"" + root.wstring() + L"\"";
        storage::DownloadRecord record;
        record.url = server.Url();
        if (winhttp) record.engine = transfer::Engine::WinHttp;
        if (segmented) { record.winHttpSegments = 4; record.winHttpBytesPerSecond = 4 * 1024 * 1024; }
        record.filename = L"payload.bin";
        record.destinationPath = (directory.path / L"payload.bin").wstring();
        record.dateAdded = 134405280000000000LL;
        record.dateModified = record.dateAdded;
        {
            EsentDatabase database(DatabasePaths::Create(root));
            {
                storage::DownloadStore store(database);
                record.id = store.Insert(record);
            }
            database.Close();
        }
        {
            ChildProcess child(argv[1], arguments);
            const DWORD pid = GetProcessId(child.Handle());
            HWND window = Find(pid, L"AtomDL");
            RemoteList rows(child.Handle(), GetDlgItem(window, IDC_DOWNLOADS));
            rows.Wait(1, 0, 6, L"Queued");
            rows.Select(0);
            PostMessageW(window, WM_COMMAND, ID_DOWNLOAD_START, 0);
            HWND dialog = Find(pid, L"Choose download destination");
            Save(dialog);
            rows.Wait(1, 0, 6, L"Downloading");
            if (winhttp) Sleep(750);
            PostMessageW(window, WM_COMMAND, ID_DOWNLOAD_PAUSE, 0);
            rows.Wait(1, 0, 6, L"Paused");
            PostMessageW(window, WM_COMMAND, ID_DOWNLOAD_PROPERTIES, 0);
            HWND properties = Find(pid, L"Download properties");
            wchar_t text[2048]{};
            SendMessageW(GetDlgItem(properties, IDC_BITS_DETAILS), WM_GETTEXT, 2048, reinterpret_cast<LPARAM>(text));
            Require(std::wstring_view(text).find(winhttp ? L"WinHTTP" : L"Job GUID:") != std::wstring_view::npos, "Native properties");
            PostMessageW(properties, WM_COMMAND, IDOK, 0);
            if (!winhttp)
            {
                PostMessageW(window, WM_COMMAND, ID_BITS_PRIORITY_HIGH, 0);
                PostMessageW(window, WM_COMMAND, ID_BITS_PRIORITY_FOREGROUND, 0);
            }
            PostMessageW(window, WM_COMMAND, ID_DOWNLOAD_START, 0);
            rows.Wait(1, 0, 6, L"Downloading");
            if (winhttp)
            {
                Sleep(750);
                child.Kill();
                Require(!std::filesystem::exists(record.destinationPath), "Process exit before finalization");
            }
            else
            {
                PostMessageW(window, WM_CLOSE, 0, 0);
                child.Wait();
            }
        }
        {
            ChildProcess child(argv[1], arguments);
            HWND window = Find(GetProcessId(child.Handle()), L"AtomDL");
            RemoteList rows(child.Handle(), GetDlgItem(window, IDC_DOWNLOADS));
            if (winhttp)
            {
                rows.Wait(1, 0, 6, L"Paused");
                rows.Select(0);
                PostMessageW(window, WM_COMMAND, ID_DOWNLOAD_START, 0);
            }
            rows.Wait(1, 0, 6, L"Completed");
            Require(rows.Text(0, 3) == L"100%", "Completed progress");
            PostMessageW(window, WM_CLOSE, 0, 0);
            child.Wait();
        }
        Verify(record.destinationPath, server.Payload());
        {
            EsentDatabase database(DatabasePaths::Create(root));
            {
                storage::DownloadStore store(database);
                const auto saved = store.Get(record.id);
                Require(saved && saved->engine == record.engine && saved->status == DownloadStatus::Completed &&
                    (winhttp ? !saved->bitsJobId && (segmented ? saved->winHttpValidator.empty() && saved->winHttpSegments == 4 && saved->winHttpBytesPerSecond == record.winHttpBytesPerSecond : !saved->winHttpValidator.empty()) : saved->bitsJobId && saved->bitsState == BG_JOB_STATE_ACKNOWLEDGED) &&
                    saved->downloadedBytes == static_cast<std::int64_t>(server.Payload().size()), "Persisted final state");
            }
            database.Close();
        }
        if (winhttp) Require(server.ranges > 0, "WinHTTP range retrieval");
        if (segmented) Require(server.peakGets >= 2, "Parallel segment retrieval");
        std::cout << (segmented ? "segmented_winhttp" : winhttp ? "winhttp" : "bits") << "_gui_start_save_pause_resume_properties_restart=passed bytes=" << server.Payload().size() << '\n';
        return 0;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
