#include "DownloadToolbar.h"
#include "../../resources/resource.h"
#include <afxcmn.h>

bool DownloadToolbar::CreateBar(CWnd* parent)
{
    if (!CreateEx(parent, TBSTYLE_FLAT,
                  WS_CHILD | WS_VISIBLE | CBRS_TOP | CBRS_TOOLTIPS |
                  CBRS_FLYBY | CBRS_SIZE_FIXED, CRect(0, 0, 0, 0), ID_BAR_DOWNLOAD))
        return false;
    if (!LoadToolBar(IDR_DOWNLOAD_TOOLBAR))
        return false;

    const wchar_t* labels[] = {L"Add URL", L"Start", L"Pause", L"Stop", L"Retry", L"Remove", L"Open folder"};
    for (int index = 0; index < static_cast<int>(_countof(labels)); ++index)
    {
        SetButtonText(index, labels[index]);
        SetButtonStyle(index, GetButtonStyle(index) | TBBS_DISABLED);
    }
    GetToolBarCtrl().SendMessage(TB_SETMAXTEXTROWS, 1);
    SetSizes(CSize(76, 50), CSize(24, 24));
    return true;
}
