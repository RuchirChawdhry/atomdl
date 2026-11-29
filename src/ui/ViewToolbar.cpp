#include "ViewToolbar.h"
#include "../../resources/resource.h"
#include <afxcmn.h>

bool ViewToolbar::CreateBar(CWnd* parent)
{
    if (!CreateEx(parent, TBSTYLE_FLAT | TBSTYLE_LIST,
                  WS_CHILD | WS_VISIBLE | CBRS_TOP | CBRS_TOOLTIPS |
                  CBRS_FLYBY | CBRS_SIZE_FIXED, CRect(0, 0, 0, 0), ID_BAR_VIEW))
        return false;
    if (!LoadToolBar(IDR_VIEW_TOOLBAR))
        return false;

    const wchar_t* labels[] = {L"Categories", L"Columns", L"Refresh", L"Settings"};
    for (int index = 0; index < static_cast<int>(_countof(labels)); ++index)
    {
        SetButtonText(index, labels[index]);
        SetButtonStyle(index, GetButtonStyle(index) | TBBS_DISABLED);
    }
    GetToolBarCtrl().SendMessage(TB_SETMAXTEXTROWS, 1);
    SetSizes(CSize(84, 28), CSize(16, 16));
    return true;
}
