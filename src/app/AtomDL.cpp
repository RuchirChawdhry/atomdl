#include "MainFrame.h"
#include "../ipc/UiMailbox.h"
#include <string>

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
        INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_LISTVIEW_CLASSES | ICC_PROGRESS_CLASS};
        InitCommonControlsEx(&controls);

        MainFrame* frame = new MainFrame();
        if (!frame->Create(nullptr, L"AtomDL", WS_OVERLAPPEDWINDOW,
                           CRect(0, 0, 900, 600)))
        {
            exitCode = 1;
            return FALSE;
        }

        m_pMainWnd = frame;
        if (!frame->CreateControls())
        {
            exitCode = 1;
            frame->DestroyWindow();
            return FALSE;
        }

        const CString command(m_lpCmdLine);
        if (command == L"--smoke-test" || command == L"--mailslot-ui-test")
        {
            if (command == L"--mailslot-ui-test")
                exitCode = TestProgress(*frame) ? 0 : 1;
            frame->DestroyWindow();
            return FALSE;
        }

        frame->ShowWindow(m_nCmdShow);
        frame->UpdateWindow();
        return TRUE;
    }

    int ExitInstance() override
    {
        CWinApp::ExitInstance();
        return exitCode;
    }

private:
    int exitCode = 0;
};

AtomDLApp app;
