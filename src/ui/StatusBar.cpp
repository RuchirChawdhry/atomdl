#include "StatusBar.h"
#include "../../resources/resource.h"

bool StatusBar::CreateBar(CWnd* parent)
{
    const UINT indicators[] = {ID_SEPARATOR, ID_STATUS_COUNT, ID_STATUS_ACTIVE, ID_STATUS_SPEED};
    if (!Create(parent) || !SetIndicators(indicators, _countof(indicators)))
        return false;
    SetPaneInfo(0, ID_SEPARATOR, SBPS_STRETCH | SBPS_NOBORDERS, 120);
    SetPaneInfo(1, ID_STATUS_COUNT, SBPS_NORMAL, 110);
    SetPaneInfo(2, ID_STATUS_ACTIVE, SBPS_NORMAL, 95);
    SetPaneInfo(3, ID_STATUS_SPEED, SBPS_NORMAL, 140);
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
