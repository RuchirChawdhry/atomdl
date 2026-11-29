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
        Require(atoms::Read(frame.window, L"AtomDL.SchemaVersion") == 2, "Schema");
        Require(atoms::Endpoints(frame).size() == 5, "Five actual endpoints");
        WaitValue(frame.window, L"AtomDL.VisibleRows", 1);
        std::cout << "native_component_discovery=passed count=" << count << " endpoints=5\n";
        PostMessageW(frame.window, WM_CLOSE, 0, 0);
        app.Wait();
        return 0;
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
