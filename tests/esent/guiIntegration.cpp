#include "DownloadStore.h"
#include "ChildProcess.h"
#include "TestDirectory.h"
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
    for (int attempt = 0; attempt < 200; ++attempt)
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
        for (int attempt = 0; attempt < 200; ++attempt)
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

int wmain(int argc, wchar_t** argv)
{
    try
    {
        Require(argc == 2, "AtomDL executable required");
        const TestDirectory directory(L"external-gui");
        const std::wstring arguments = L"--catalog-path \"" + directory.path.wstring() + L"\"";
        storage::DownloadRecord record;
        record.url = L"https://example.com/seed.zip";
        record.filename = L"seed.zip";
        record.totalBytes = 1000;
        record.dateAdded = 10;
        record.dateModified = 10;
        {
            EsentDatabase database(DatabasePaths::Create(directory.path));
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
            HWND list = GetDlgItem(window, IDC_DOWNLOADS);
            RemoteList rows(child.Handle(), list);
            rows.Wait(1, 0, 0, L"seed.zip");

            ipc::StorageCommand update;
            update.operation = ipc::StorageOp::Update;
            record.status = DownloadStatus::Downloading;
            record.downloadedBytes = 500;
            record.dateModified = 20;
            update.record = record;
            Send(pid, update);
            rows.Wait(1, 0, 3, L"50%");
            Require(rows.Text(0, 6) == L"Downloading", "Updated native status");

            ipc::StorageCommand insert;
            insert.operation = ipc::StorageOp::Insert;
            insert.record.filename = L"external.zip";
            insert.record.url = L"https://example.com/external.zip";
            insert.record.dateAdded = 30;
            insert.record.dateModified = 30;
            Send(pid, insert);
            rows.Wait(2, 1, 0, L"external.zip");

            // Use the real modal dialog, not its internal parser directly.
            PostMessageW(window, WM_COMMAND, ID_ADD_URL, 0);
            HWND dialog = Find(pid, L"Add URL");
            SendMessageW(GetDlgItem(dialog, IDC_URL_EDIT), WM_SETTEXT, 0,
                         reinterpret_cast<LPARAM>(L"https://example.com/dialog.zip?x=1"));
            PostMessageW(dialog, WM_COMMAND, IDOK, 0);
            rows.Wait(3, 2, 0, L"dialog.zip");

            rows.Select(1);
            PostMessageW(window, WM_COMMAND, ID_DOWNLOAD_REMOVE, 0);
            rows.Wait(2, 1, 0, L"dialog.zip");
            PostMessageW(window, WM_CLOSE, 0, 0);
            child.Wait();
        }
        {
            ChildProcess child(argv[1], arguments);
            HWND window = Find(GetProcessId(child.Handle()), L"AtomDL");
            RemoteList rows(child.Handle(), GetDlgItem(window, IDC_DOWNLOADS));
            rows.Wait(2, 1, 0, L"dialog.zip");
            Require(rows.Text(0, 3) == L"50%" && rows.Text(0, 6) == L"Downloading", "Persisted native values");
            PostMessageW(window, WM_CLOSE, 0, 0);
            child.Wait();
        }
        {
            EsentDatabase database(DatabasePaths::Create(directory.path));
            {
                storage::DownloadStore store(database);
                const auto records = store.Enumerate();
                Require(records.size() == 2 && records[0] == record &&
                        records[1].url == L"https://example.com/dialog.zip?x=1" &&
                        records[1].filename == L"dialog.zip", "Persisted database values");
            }
            database.Close();
        }
        std::cout << "external_mailslot_update_insert=passed native_dialog=passed remove=passed gui_restart=passed exact_database=passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
