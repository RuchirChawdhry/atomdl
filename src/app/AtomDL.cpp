#include <afxwin.h>

class AtomDLApp final : public CWinApp
{
public:
    BOOL InitInstance() override
    {
        CWinApp::InitInstance();

        CFrameWnd* frame = new CFrameWnd();
        if (!frame->Create(nullptr, L"AtomDL", WS_OVERLAPPEDWINDOW,
                           CRect(0, 0, 900, 600)))
        {
            exitCode = 1;
            return FALSE;
        }

        m_pMainWnd = frame;

        // The smoke test creates and destroys a real native MFC window.
        if (CString(m_lpCmdLine) == L"--smoke-test")
        {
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
