#include "MainFrame.h"

// Activate the Windows visual styles used by the MFC Explorer sample.
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#include "../ipc/UiMailbox.h"
#include <string>
#include <thread>
#include <chrono>
#include <array>
#include <memory>
#include "StorageWorker.h"
#include "BitsWorker.h"
#include "WinHttpWorker.h"

namespace
{
bool SendProgress(const wchar_t* name, std::uint32_t value)
{
    HANDLE sender = CreateFileW(name, GENERIC_WRITE, FILE_SHARE_READ,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (sender == INVALID_HANDLE_VALUE)
        return false;
    DWORD bytes = 0;
    const BOOL result = WriteFile(sender, &value, sizeof(value), &bytes, nullptr);
    CloseHandle(sender);
    return result && bytes == sizeof(value);
}

bool TestProgress(MainFrame& frame)
{
    const std::wstring name = LR"(\\.\mailslot\AtomDL\UI-Test-)" +
        std::to_wstring(GetCurrentProcessId());
    UiMailbox mailbox;
    if (!mailbox.Open(name.c_str()) || !SendProgress(name.c_str(), 63))
        return false;
    if (WaitForSingleObject(mailbox.Event(), 2000) != WAIT_OBJECT_0)
        return false;
    std::uint32_t value = 0;
    if (!mailbox.Take(value))
        return false;
    frame.ApplyProgress(value);
    return frame.HasProgress(63);
}
}

class AtomDLApp final : public CWinApp
{
public:
    BOOL InitInstance() override
    {
        CWinApp::InitInstance();
        INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_LISTVIEW_CLASSES | ICC_PROGRESS_CLASS | ICC_TREEVIEW_CLASSES | ICC_BAR_CLASSES};
        InitCommonControlsEx(&controls);

        MainFrame* frame = new MainFrame();
        if (!frame->Create(nullptr, L"AtomDL", WS_OVERLAPPEDWINDOW,
                           CRect(0, 0, 900, 600)))
        {
            exitCode = 1;
            return FALSE;
        }

        m_pMainWnd = frame;
        CString command(m_lpCmdLine);
        const CString observerOption(L"--state-observer ");
        if (command.Left(observerOption.GetLength()) == observerOption)
        {
            const int end = command.Find(L' ', observerOption.GetLength());
            if (end < 0)
            {
                exitCode = 1;
                frame->DestroyWindow();
                return FALSE;
            }
            frame->SetStateObserver(command.Mid(observerOption.GetLength(), end - observerOption.GetLength()).GetString());
            command = command.Mid(end + 1);
        }
        if (!frame->CreateControls(command == L"--demo" || command == L"--mailslot-ui-test" ||
                                   command == L"--mailslot-loop-test" || command == L"--interface-test"))
        {
            exitCode = 1;
            frame->DestroyWindow();
            return FALSE;
        }

        if (command == L"--smoke-test" || command == L"--mailslot-ui-test" || command == L"--interface-test")
        {
            if (command == L"--mailslot-ui-test")
                exitCode = TestProgress(*frame) ? 0 : 1;
            if (command == L"--interface-test")
                exitCode = frame->TestInterface() ? 0 : 1;
            frame->DestroyWindow();
            return FALSE;
        }

        catalogTest = command == L"--catalog-test";
        const CString pathOption(L"--catalog-path ");
        const bool alternateCatalog = command.Left(pathOption.GetLength()) == pathOption;
        if (command.IsEmpty() || catalogTest || alternateCatalog)
        {
            try
            {
                std::filesystem::path root;
                if (alternateCatalog)
                {
                    CString path = command.Mid(pathOption.GetLength());
                    path.Trim();
                    path.Trim(L"\"");
                    if (path.IsEmpty())
                        throw std::runtime_error("Missing catalog path");
                    root = std::filesystem::path(path.GetString());
                }
                else
                    root = DatabasePaths::ApplicationRoot();
                if (catalogTest)
                {
                    root = std::filesystem::temp_directory_path() /
                        (L"AtomDL-catalog-ui-" + std::to_wstring(GetCurrentProcessId()) +
                         L"-" + std::to_wstring(GetTickCount64()));
                    testRoot = root;
                    const DatabasePaths paths = DatabasePaths::Create(root);
                    storage::StorageWorker seed(paths);
                    ipc::StorageCommand insert;
                    insert.operation = ipc::StorageOp::Insert;
                    insert.record.filename = L"seed.zip";
                    insert.record.url = L"https://example.com/seed.zip";
                    insert.record.dateAdded = 10;
                    insert.record.dateModified = 10;
                    ipc::Send(seed.Slot().c_str(), ipc::Encode(insert));
                    insert.record.filename = L"finished.zip";
                    insert.record.url = L"https://example.com/finished.zip";
                    insert.record.status = DownloadStatus::Completed;
                    insert.record.totalBytes = 200;
                    insert.record.downloadedBytes = 200;
                    insert.record.dateAdded = 20;
                    insert.record.dateModified = 20;
                    ipc::Send(seed.Slot().c_str(), ipc::Encode(insert));
                    seed.Stop();
                }
                catalog.Open(ipc::CatalogSlot().c_str());
                worker = std::make_unique<storage::StorageWorker>(
                    DatabasePaths::Create(root), ipc::CatalogSlot(), !catalogTest, !catalogTest);
                if (!catalogTest)
                {
                    bitsWorker = std::make_unique<bits::Worker>(ipc::BitsEventsSlot(), bits::CatalogScope(root));
                    winHttpWorker = std::make_unique<transfer::WinHttpWorker>();
                    ipc::StorageCommand reconcile;
                    reconcile.operation = ipc::StorageOp::ReconcileBits;
                    ipc::Send(worker->Slot().c_str(), ipc::Encode(reconcile));
                }
                frame->ConnectCatalog(worker->Slot(), !catalogTest);
            }
            catch (const std::exception& error)
            {
                const CStringA detail(error.what());
                if (!catalogTest && !alternateCatalog)
                    AfxMessageBox(CString(detail), MB_OK | MB_ICONERROR);
                else
                    OutputDebugStringA(error.what());
                exitCode = 1;
                frame->DestroyWindow();
                return FALSE;
            }
        }

        loopTest = command == L"--mailslot-loop-test";
        slotName = LR"(\\.\mailslot\AtomDL\UI-)" +
            std::to_wstring(GetCurrentProcessId());
        if (!mailbox.Open(slotName.c_str()))
        {
            exitCode = 1;
            frame->DestroyWindow();
            return FALSE;
        }

        frame->PublishEndpoints();
        frame->ShowWindow(m_nCmdShow);
        frame->UpdateWindow();
        return TRUE;
    }

    int Run() override
    {
        constexpr std::array<std::uint32_t, 3> expected{17, 42, 63};
        std::jthread writer;
        if (loopTest)
        {
            const HWND window = m_pMainWnd->GetSafeHwnd();
            writer = std::jthread([this, window, expected]()
            {
                // Test-only delay: let the UI enter its blocking wait.
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                PostMessageW(window, WM_NULL, 0, 0);
                for (const std::uint32_t value : expected)
                    if (!SendProgress(slotName.c_str(), value))
                        return;
            });
        }

        bool guiInputSeen = false;
        std::size_t received = 0;
        BOOL idle = TRUE;
        LONG idleCount = 0;
        HANDLE events[] = {mailbox.Event(), catalog.Event()};
        const DWORD eventCount = worker ? 2 : 1;

        for (;;)
        {
            MSG message{};
            while (idle && !PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE))
            {
                if (!OnIdle(idleCount++))
                    idle = FALSE;
            }

            const DWORD ready = MsgWaitForMultipleObjectsEx(
                eventCount, events, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);

            if (ready == WAIT_OBJECT_0 && m_pMainWnd != nullptr)
            {
                std::uint32_t value = 0;
                MainFrame* frame = static_cast<MainFrame*>(m_pMainWnd);
                if (!mailbox.Take(value))
                {
                    exitCode = 1;
                    frame->DestroyWindow();
                }
                else
                {
                    if (!worker)
                        frame->ApplyProgress(value);
                    if (loopTest)
                    {
                        if (received >= expected.size() ||
                            value != expected[received] || !frame->HasProgress(value))
                        {
                            exitCode = 1;
                            frame->DestroyWindow();
                        }
                        else
                            ++received;
                    }
                    if (m_pMainWnd != nullptr && !mailbox.Arm())
                    {
                        exitCode = 1;
                        frame->DestroyWindow();
                    }
                }
            }
            else if (worker && ready == WAIT_OBJECT_0 + 1 && m_pMainWnd != nullptr)
            {
                try
                {
                    const ipc::CatalogEvent event = ipc::DecodeEvent(catalog.TakeView());
                    MainFrame* frame = static_cast<MainFrame*>(m_pMainWnd);
                    frame->ApplyCatalogEvent(event);
                    catalog.Arm();
                    idle = TRUE;
                    idleCount = 0;
                    if (catalogTest)
                    {
                        const int result = event.type == ipc::CatalogEventType::Error ? -1 :
                            event.type == ipc::CatalogEventType::End ? frame->AdvanceCatalogTest() : 0;
                        if (result != 0)
                        {
                            exitCode = result == 1 ? 0 : 1;
                            frame->DestroyWindow();
                        }
                    }
                }
                catch (const std::exception& error)
                {
                    OutputDebugStringA(error.what());
                    exitCode = 1;
                    m_pMainWnd->DestroyWindow();
                }
            }
            else if (ready != WAIT_OBJECT_0 && ready != WAIT_OBJECT_0 + eventCount)
            {
                exitCode = 1;
                if (m_pMainWnd != nullptr)
                    m_pMainWnd->DestroyWindow();
                return ExitInstance();
            }

            // Pump one native GUI message even when mailslot data is ready.
            if (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
            {
                if (message.message == WM_QUIT)
                    return ExitInstance();
                if (!PreTranslateMessage(&message))
                {
                    TranslateMessage(&message);
                    DispatchMessageW(&message);
                }

                if (loopTest && message.message == WM_NULL &&
                    m_pMainWnd != nullptr && message.hwnd == m_pMainWnd->GetSafeHwnd())
                    guiInputSeen = true;

                if (IsIdleMessage(&message))
                {
                    idle = TRUE;
                    idleCount = 0;
                }
            }

            if (loopTest && received == expected.size() && guiInputSeen &&
                m_pMainWnd != nullptr)
                m_pMainWnd->DestroyWindow();
        }
    }

    int ExitInstance() override
    {
        winHttpWorker.reset();
        bitsWorker.reset();
        worker.reset();
        if (!testRoot.empty())
        {
            std::error_code error;
            std::filesystem::remove_all(testRoot, error);
        }
        CWinApp::ExitInstance();
        return exitCode;
    }

private:
    int exitCode = 0;
    bool loopTest = false;
    bool catalogTest = false;
    std::filesystem::path testRoot;
    std::wstring slotName;
    UiMailbox mailbox;
    ipc::DatagramMailbox catalog;
    std::unique_ptr<storage::StorageWorker> worker;
    std::unique_ptr<bits::Worker> bitsWorker;
    std::unique_ptr<transfer::WinHttpWorker> winHttpWorker;
};

AtomDLApp app;
