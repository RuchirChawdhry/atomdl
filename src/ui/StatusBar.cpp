#include "StatusBar.h"
#include "../../resources/resource.h"

BEGIN_MESSAGE_MAP(StatusBar, CStatusBar)
    ON_WM_SIZE()
END_MESSAGE_MAP()

bool StatusBar::CreateBar(CWnd* parent)
{
    const UINT indicators[] = {ID_STATUS_READY, ID_STATUS_COUNT, ID_STATUS_ACTIVE, ID_STATUS_SPEED, ID_STATUS_PROGRESS};
    if (!Create(parent) || !SetIndicators(indicators, _countof(indicators)))
        return false;
    SetPaneInfo(0, ID_STATUS_READY, SBPS_STRETCH | SBPS_NOBORDERS, 80);
    SetPaneInfo(1, ID_STATUS_COUNT, SBPS_NOBORDERS, 100);
    SetPaneInfo(2, ID_STATUS_ACTIVE, SBPS_NOBORDERS, 85);
    SetPaneInfo(3, ID_STATUS_SPEED, SBPS_NOBORDERS, 110);
    SetPaneInfo(4, ID_STATUS_PROGRESS, SBPS_NOBORDERS, 140);
    SetPaneText(4, L"");
    if (!progress.Create(WS_CHILD, CRect(0, 0, 0, 0), this, IDC_PROGRESS))
        return false;
    progress.SetRange32(0, 100);
    SetPaneText(0, L"Ready");
    SetCounts(0, 0);
    SetSpeed(L"--");
    return true;
}

void StatusBar::SetCounts(int total, int active)
{
    CString text;
    text.Format(L"%d downloads", total);
    SetPaneText(1, text);
    text.Format(L"Active: %d", active);
    SetPaneText(2, text);
}

void StatusBar::SetSpeed(const wchar_t* speed)
{
    CString text;
    text.Format(L"Speed: %s", speed);
    SetPaneText(3, text);
}

void StatusBar::SetProgress(int value)
{
    progress.SetPos(value);
}

int StatusBar::GetProgress() const
{
    return progress.GetPos();
}

void StatusBar::ShowProgress(bool show)
{
    SetPaneInfo(4, ID_STATUS_PROGRESS, SBPS_NOBORDERS, show ? 140 : 0);
    progress.ShowWindow(show ? SW_SHOW : SW_HIDE);
    LayoutProgress();
}

void StatusBar::LayoutProgress()
{
    if (progress.GetSafeHwnd() == nullptr)
        return;
    CRect bounds;
    GetItemRect(4, &bounds);
    bounds.DeflateRect(3, 3);
    if (bounds.Width() > 0 && bounds.Height() > 0)
        progress.MoveWindow(bounds);
}

void StatusBar::OnSize(UINT type, int width, int height)
{
    CStatusBar::OnSize(type, width, height);
    LayoutProgress();
}
