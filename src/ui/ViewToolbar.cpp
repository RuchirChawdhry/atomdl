#include "ViewToolbar.h"
#include "../../resources/resource.h"
#include <afxcmn.h>
#include <commctrl.h>

bool ViewToolbar::CreateBar(CWnd* parent)
{
    if (!CreateEx(parent, TBSTYLE_FLAT | TBSTYLE_LIST,
                  WS_CHILD | WS_VISIBLE | CBRS_TOP | CBRS_TOOLTIPS |
                  CBRS_FLYBY | CBRS_SIZE_FIXED, CRect(0, 0, 0, 0), ID_BAR_VIEW))
        return false;

    const UINT ids[] = {ID_VIEW_CATEGORIES, ID_VIEW_COLUMNS, ID_VIEW_REFRESH, ID_TOOLS_SETTINGS};
    const wchar_t* labels[] = {L"Categories", L"Columns", L"Refresh", L"Settings"};

    if (!SetButtons(ids, _countof(ids)))
        return false;
    GetToolBarCtrl().SendMessage(TB_LOADIMAGES, IDB_VIEW_SMALL_COLOR,
                                  reinterpret_cast<LPARAM>(HINST_COMMCTRL));
    const int images[] = {VIEW_PARENTFOLDER, VIEW_DETAILS, I_IMAGENONE, I_IMAGENONE};
    for (int index = 0; index < static_cast<int>(_countof(ids)); ++index)
    {
        SetButtonInfo(index, ids[index], TBBS_BUTTON | TBBS_DISABLED, images[index]);
        SetButtonText(index, labels[index]);
    }
    GetToolBarCtrl().SendMessage(TB_SETMAXTEXTROWS, 1);
    SetSizes(CSize(112, 30), CSize(16, 16));
    return true;
}
