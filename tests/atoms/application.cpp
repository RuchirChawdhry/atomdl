#include "WindowProperties.h"
#include "GlobalAccess.h"
#include "../esent/ChildProcess.h"
#include "../esent/TestDirectory.h"
#include "DownloadStore.h"
#include "../../resources/resource.h"
#include <commctrl.h>
#include <chrono>
#include <algorithm>

atoms::Component WaitFrame(DWORD pid)
{
    for (unsigned attempt = 0; attempt < 200; ++attempt)
    {
        for (const auto& component : atoms::Discover())
            if (component.process == pid && component.role == L"AtomDL.MainFrame" &&
                atoms::Read(component.window, L"AtomDL.EndpointFlags"))
                return component;
        Sleep(25);
    }
    throw std::runtime_error("AtomDL semantic frame not found");
}
void WaitValue(HWND window, const wchar_t* name, ULONG_PTR expected)
{
    for (unsigned attempt = 0; attempt < 200; ++attempt)
    {
        if (atoms::Read(window, name) == expected) return;
        Sleep(25);
    }
    throw std::runtime_error("Window property did not reach expected value");
}
int wmain(int argc, wchar_t** argv)
{
    try
    {
        Require(argc == 3, "AtomDL executable and mode");
        if (const int access = GlobalExperimentAccess()) return access;
        const std::wstring mode = argv[2];
        const TestDirectory directory(L"atoms-application");
        const auto paths = DatabasePaths::Create(directory.path);
        {
            EsentDatabase database(paths);
            {
                storage::DownloadStore store(database);
                storage::DownloadRecord record;
                record.filename = L"example.zip";
                record.url = L"https://example.com/example.zip";
                record.dateAdded = 10;
                record.dateModified = 10;
                Require(store.Insert(record) == 1, "Seed ID");
            }
            database.Close();
        }
        ChildProcess app(argv[1], L"--catalog-path \"" + directory.path.wstring() + L"\"");
        const DWORD pid = GetProcessId(app.Handle());
        const auto frame = WaitFrame(pid);
        const auto all = atoms::Discover();
        unsigned count = 0;
        for (const auto& item : all) if (item.process == pid) ++count;
        Require(count == 9, "Nine semantic windows");
        Require(atoms::Read(frame.window, L"AtomDL.ProcessId") == pid, "Published PID");
        Require(atoms::Read(frame.window, L"AtomDL.SchemaVersion") == 3, "Schema");
        Require(atoms::Endpoints(frame).size() == 5, "Five actual endpoints");
        WaitValue(frame.window, L"AtomDL.VisibleRows", 1);
        if (mode == L"performance")
        {
            constexpr unsigned count = 100;
            const auto start = std::chrono::steady_clock::now();
            for (unsigned i = 0; i < count; ++i)
            {
                PostMessageW(frame.window, WM_COMMAND, ID_VIEW_CATEGORIES, 0);
                WaitValue(frame.window, L"AtomDL.SidebarVisible", i % 2);
            }
            const double ms = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - start).count();
            const auto reads = std::chrono::steady_clock::now();
            for (unsigned i = 0; i < 10000; ++i)
                Require(atoms::Read(frame.window, L"AtomDL.SidebarVisible") == 1, "Read published state");
            std::cout << "ui_toggles=" << count << " elapsed_ms=" << ms
                << " external_reads=10000 read_ms=" << std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - reads).count() << '\n';
        }
        if (mode == L"state")
        {
            HWND list = GetDlgItem(frame.window, IDC_DOWNLOADS);
            HWND tree = GetDlgItem(frame.window, IDC_CATEGORIES);
            LVITEMW item{};
            item.stateMask = LVIS_SELECTED;
            item.state = LVIS_SELECTED;
            void* remote = VirtualAllocEx(app.Handle(), nullptr, sizeof(item), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            Require(remote != nullptr, "Remote selection");
            Require(WriteProcessMemory(app.Handle(), remote, &item, sizeof(item), nullptr), "Selection item");
            Require(SendMessageW(list, LVM_SETITEMSTATE, 0, reinterpret_cast<LPARAM>(remote)), "Select native row");
            VirtualFreeEx(app.Handle(), remote, 0, MEM_RELEASE);
            WaitValue(frame.window, L"AtomDL.SelectedDownload", 1);
            WaitValue(frame.window, L"AtomDL.SelectionCount", 1);
            const HTREEITEM root = reinterpret_cast<HTREEITEM>(SendMessageW(tree, TVM_GETNEXTITEM, TVGN_ROOT, 0));
            const HTREEITEM queued = reinterpret_cast<HTREEITEM>(SendMessageW(tree, TVM_GETNEXTITEM, TVGN_CHILD,
                reinterpret_cast<LPARAM>(root)));
            SendMessageW(tree, TVM_SELECTITEM, TVGN_CARET, reinterpret_cast<LPARAM>(queued));
            WaitValue(frame.window, L"AtomDL.ActiveCategory", 1);
            PostMessageW(frame.window, WM_COMMAND, ID_VIEW_CATEGORIES, 0);
            WaitValue(frame.window, L"AtomDL.SidebarVisible", 0);
            PostMessageW(frame.window, WM_COMMAND, ID_VIEW_CATEGORIES, 0);
            WaitValue(frame.window, L"AtomDL.SidebarVisible", 1);
            std::cout << "native_state_consistency=passed\n";
        }
        std::cout << "native_component_discovery=passed count=" << count << " endpoints=5\n";
        PostMessageW(frame.window, WM_CLOSE, 0, 0);
        app.Wait();
        if (mode == L"cleanup")
        {
            for (const auto& item : atoms::Discover())
                Require(item.process != pid, "No stale HWND after exit");
            Require(!IsWindow(frame.window), "Frame destroyed");
            std::cout << "orderly_window_cleanup=passed\n";
        }
        return 0;
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
