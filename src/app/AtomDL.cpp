#include "MainFrame.h"
#include <afxwinappex.h>
#include <afxvisualmanagervs2008.h>

// Activate the Windows visual styles used by the MFC Explorer sample.
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#include "../ipc/UiMailbox.h"
#include <string>
#include <thread>
#include <chrono>
#include <vector>
#include <cstring>
#include <memory>
#include "StorageWorker.h"
#include "BitsWorker.h"
#include "WinHttpWorker.h"

namespace
{
bool TestProgress(MainFrame& frame)
{
    const std::wstring name = LR"(\\.\mailslot\AtomDL\UI-Test-)" +
        std::to_wstring(GetCurrentProcessId());
    ipc::UiMailbox mailbox;
    mailbox.Open(name.c_str(), sizeof(std::uint32_t));
    const ipc::DatagramSender sender(name.c_str());
    const std::uint32_t expected = 63;
    sender.Write(std::as_bytes(std::span{&expected, 1}));
    SleepEx(2000, TRUE);
    if (!mailbox.Ready())
        return false;
    const auto data = mailbox.TakeView();
    std::uint32_t progress;
    std::memcpy(&progress, data.data(), sizeof(progress));
    frame.ApplyProgress(progress);
    return frame.HasProgress(63);
}
}

class AtomDLApp final : public CWinAppEx
{
public:
    BOOL InitInstance() override
    {
        CWinAppEx::InitInstance();
        SetRegistryKey(L"AtomDL");
        CMFCVisualManager::SetDefaultManager(RUNTIME_CLASS(CMFCVisualManagerVS2008));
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
                                   command == L"--mailslot-loop-test" || command == L"--mailslot-loop-burst-test" ||
                                   command == L"--interface-test"))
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

        burstTest = command == L"--mailslot-loop-burst-test";
        loopTest = burstTest || command == L"--mailslot-loop-test";
        slotName = LR"(\\.\mailslot\AtomDL\UI-)" +
            std::to_wstring(GetCurrentProcessId());
        try
        {
            mailbox.Open(slotName.c_str(), sizeof(std::uint32_t));
        }
        catch (const std::exception& error)
        {
            OutputDebugStringA(error.what());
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
        std::vector<std::uint32_t> expected{17, 42, 63};
        if (burstTest)
        {
            expected.resize(1000);
            for (std::size_t i = 0; i < expected.size(); ++i)
                expected[i] = static_cast<std::uint32_t>(i % 101);
        }
        std::jthread writer;
        if (loopTest)
        {
            const HWND window = m_pMainWnd->GetSafeHwnd();
            writer = std::jthread([this, window, expected]()
            {
                // Test-only delay: let the UI enter its blocking wait.
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                const ipc::DatagramSender sender(slotName.c_str());
                for (std::size_t i = 0; i < expected.size(); ++i)
                {
                    if (i == expected.size() / 2)
                        PostMessageW(window, WM_NULL, 0, 0);
                    sender.Write(std::as_bytes(std::span{&expected[i], 1}));
                }
            });
        }

        bool guiInputSeen = false;
        std::size_t received = 0;
        BOOL idle = TRUE;
        LONG idleCount = 0;

        for (;;)
        {
            MSG message{};
            while (idle && !PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE))
            {
                if (!OnIdle(idleCount++))
                    idle = FALSE;
            }

            // APC callbacks only mark a completed receive. Apply native UI
            // changes here, outside the callback, to avoid nested UI dispatch.
            if (!mailbox.Ready() && !catalog.Ready())
            {
                const DWORD wake = MsgWaitForMultipleObjectsEx(
                    0, nullptr, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE | MWMO_ALERTABLE);
                if (wake == WAIT_FAILED)
                {
                    exitCode = 1;
                    if (m_pMainWnd != nullptr)
                        m_pMainWnd->DestroyWindow();
                    return ExitInstance();
                }
            }

            if (mailbox.Ready() && m_pMainWnd != nullptr)
            {
                const auto data = mailbox.TakeView();
                std::uint32_t value;
                std::memcpy(&value, data.data(), sizeof(value));
                MainFrame* frame = static_cast<MainFrame*>(m_pMainWnd);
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
                if (m_pMainWnd != nullptr)
                    mailbox.Arm();
            }
            if (catalog.Ready() && m_pMainWnd != nullptr)
            {
                try
                {
                    const ipc::CatalogEvent event = ipc::DecodeEvent(catalog.TakeView());
                    MainFrame* frame = static_cast<MainFrame*>(m_pMainWnd);
                    frame->ApplyCatalogEvent(event);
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
                    if (m_pMainWnd != nullptr)
                        catalog.Arm();
                }
                catch (const std::exception& error)
                {
                    OutputDebugStringA(error.what());
                    exitCode = 1;
                    if (m_pMainWnd != nullptr)
                        m_pMainWnd->DestroyWindow();
                }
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
        catalog.Close();
        mailbox.Close();
        if (!testRoot.empty())
        {
            std::error_code error;
            std::filesystem::remove_all(testRoot, error);
        }
        CWinAppEx::ExitInstance();
        return exitCode;
    }

private:
    int exitCode = 0;
    bool loopTest = false;
    bool burstTest = false;
    bool catalogTest = false;
    std::filesystem::path testRoot;
    std::wstring slotName;
    ipc::UiMailbox mailbox;
    ipc::UiMailbox catalog;
    std::unique_ptr<storage::StorageWorker> worker;
    std::unique_ptr<bits::Worker> bitsWorker;
    std::unique_ptr<transfer::WinHttpWorker> winHttpWorker;
};

AtomDLApp app;
