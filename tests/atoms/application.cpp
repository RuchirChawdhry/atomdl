#include "WindowProperties.h"
#include "../../src/ipc/StateNotice.h"
#include "../../src/ipc/DatagramMailbox.h"
#include <cstring>
#include "GlobalAccess.h"
#include "../esent/ChildProcess.h"
#include "../esent/TestDirectory.h"
#include "DownloadStore.h"
#include "../../resources/resource.h"
#include <commctrl.h>
#include <chrono>
#include <algorithm>

class StateObserver final
{
public:
    StateObserver()
        : slot(LR"(\\.\mailslot\AtomDL\StateTest-)" + std::to_wstring(GetCurrentProcessId()))
    {
        mailbox.Open(slot.c_str());
    }
    std::wstring Argument() const { return L"--state-observer " + slot + L" "; }
    atoms::Component WaitFrame(DWORD pid, HANDLE process)
    {
        const auto deadline = GetTickCount64() + 10000;
        for (;;)
        {
            const auto notice = Next(pid, process, deadline);
            const HWND window = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(notice.window));
            const auto endpoint = atoms::Read(window, L"AtomDL.EndpointFlags");
            if (!endpoint) continue;
            const auto role = atoms::Read(window, atoms::ComponentKey);
            Require(role.has_value(), "Atom-backed component role");
            return {window, pid, static_cast<ATOM>(*role), atoms::Name(atoms::Scope::Global, static_cast<ATOM>(*role))};
        }
    }
    void WaitValue(HWND window, const wchar_t* key, ULONG_PTR expected, HANDLE process)
    {
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        const auto deadline = GetTickCount64() + 10000;
        // One direct keyed read; additional reads occur only on actual mailslot notifications.
        while (atoms::Read(window, key) != expected)
            Next(pid, process, deadline);
    }
private:
    ipc::StateNotice Next(DWORD pid, HANDLE process, ULONGLONG deadline)
    {
        const auto now = GetTickCount64();
        Require(now < deadline, "State notification deadline");
        HANDLE handles[] = {process, mailbox.Event()};
        Require(WaitForMultipleObjects(2, handles, FALSE, static_cast<DWORD>(deadline-now)) == WAIT_OBJECT_0+1,
            "State notification missing or process exited");
        const auto bytes = mailbox.TakeView();
        Require(bytes.size() == sizeof(ipc::StateNotice), "State notice size");
        ipc::StateNotice notice{};
        std::memcpy(&notice, bytes.data(), sizeof(notice));
        mailbox.Arm();
        DWORD owner = 0;
        GetWindowThreadProcessId(reinterpret_cast<HWND>(static_cast<ULONG_PTR>(notice.window)), &owner);
        Require(owner == pid, "State notice window owner");
        return notice;
    }
    std::wstring slot;
    ipc::DatagramMailbox mailbox;
};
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
        StateObserver observer;
        ChildProcess app(argv[1], observer.Argument() + L"--catalog-path \"" + directory.path.wstring() + L"\"");
        const DWORD pid = GetProcessId(app.Handle());
        const auto frame = observer.WaitFrame(pid, app.Handle());
        const auto all = atoms::Discover();
        unsigned count = 0;
        bool menuBarFound = false;
        for (const auto& item : all)
        {
            if (item.process != pid) continue;
            ++count;
            if (item.role == L"AtomDL.MenuBar")
                menuBarFound = true;
        }
        Require(count == 10, "Ten semantic windows");
        Require(menuBarFound, "Themed menu bar semantic identity");
        Require(atoms::Read(frame.window, L"AtomDL.ProcessId") == pid, "Published PID");
        Require(atoms::Read(frame.window, L"AtomDL.SchemaVersion") == 4, "Schema");
        Require(frame.role == L"AtomDL.MainFrame", "Semantic main frame");
        Require(atoms::Endpoints(frame).size() == 5, "Five actual endpoints");
        observer.WaitValue(frame.window, L"AtomDL.VisibleRows", 1, app.Handle());
        if (mode == L"performance")
        {
            constexpr unsigned count = 100;
            const auto start = std::chrono::steady_clock::now();
            for (unsigned i = 0; i < count; ++i)
            {
                SendMessageW(frame.window, WM_COMMAND, ID_VIEW_CATEGORIES, 0);
                Require(atoms::Read(frame.window, L"AtomDL.SidebarVisible") == i % 2, "Direct atom property after command");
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
            Require(atoms::Read(frame.window, L"AtomDL.SelectedDownload") == 1, "Direct atom property after native notification");
            Require(atoms::Read(frame.window, L"AtomDL.SelectionCount") == 1, "Direct atom property after native notification");
            const HTREEITEM root = reinterpret_cast<HTREEITEM>(SendMessageW(tree, TVM_GETNEXTITEM, TVGN_ROOT, 0));
            const HTREEITEM queued = reinterpret_cast<HTREEITEM>(SendMessageW(tree, TVM_GETNEXTITEM, TVGN_CHILD,
                reinterpret_cast<LPARAM>(root)));
            SendMessageW(tree, TVM_SELECTITEM, TVGN_CARET, reinterpret_cast<LPARAM>(queued));
            Require(atoms::Read(frame.window, L"AtomDL.ActiveCategory") == 1, "Direct atom property after native notification");
            SendMessageW(frame.window, WM_COMMAND, ID_VIEW_CATEGORIES, 0);
            Require(atoms::Read(frame.window, L"AtomDL.SidebarVisible") == 0, "Direct atom property after command");
            SendMessageW(frame.window, WM_COMMAND, ID_VIEW_CATEGORIES, 0);
            Require(atoms::Read(frame.window, L"AtomDL.SidebarVisible") == 1, "Direct atom property after command");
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
