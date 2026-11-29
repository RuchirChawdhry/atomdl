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
        const CString command(m_lpCmdLine);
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

        if (command.IsEmpty())
        {
            try
            {
                catalog.Open(ipc::CatalogSlot().c_str());
                worker = std::make_unique<storage::StorageWorker>(
                    DatabasePaths::Create(DatabasePaths::ApplicationRoot()), ipc::CatalogSlot());
                frame->ConnectCatalog(worker->Slot());
            }
            catch (const std::exception& error)
            {
                const CStringA detail(error.what());
                AfxMessageBox(CString(detail), MB_OK | MB_ICONERROR);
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
                    const ipc::CatalogEvent event = ipc::DecodeEvent(catalog.Take());
                    static_cast<MainFrame*>(m_pMainWnd)->ApplyCatalogEvent(event);
                    catalog.Arm();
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
        worker.reset();
        CWinApp::ExitInstance();
        return exitCode;
    }

private:
    int exitCode = 0;
    bool loopTest = false;
    std::wstring slotName;
    UiMailbox mailbox;
    ipc::DatagramMailbox catalog;
    std::unique_ptr<storage::StorageWorker> worker;
};

AtomDLApp app;
