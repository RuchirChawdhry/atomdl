#include "ViewToolbar.h"
#include "../../resources/resource.h"
#include <afxcmn.h>
#include "NativeIcons.h"

bool ViewToolbar::CreateBar(CWnd* parent)
{
    if (!CreateEx(parent, TBSTYLE_FLAT | TBSTYLE_LIST,
                  WS_CHILD | WS_VISIBLE | CBRS_TOP | CBRS_TOOLTIPS |
                  CBRS_FLYBY | CBRS_SIZE_FIXED, CRect(0, 0, 0, 0), ID_BAR_VIEW))
        return false;
    const UINT commands[] = {ID_VIEW_CATEGORIES, ID_VIEW_COLUMNS, ID_VIEW_REFRESH, ID_TOOLS_SETTINGS};
    const wchar_t glyphs[] = {L'\uE8A0', L'\uE8A9', L'\uE72C', L'\uE713'};
    if (!SetButtons(commands, _countof(commands)) ||
        !ui::CreateGlyphImages(icons, glyphs, 16, GetSysColor(COLOR_BTNTEXT)) ||
        !ui::CreateGlyphImages(disabledIcons, glyphs, 16, GetSysColor(COLOR_GRAYTEXT)))
        return false;

    const wchar_t* labels[] = {L"Categories", L"Columns", L"Refresh", L"Settings"};
    for (int index = 0; index < static_cast<int>(_countof(labels)); ++index)
    {
        SetButtonText(index, labels[index]);
        SetButtonStyle(index, GetButtonStyle(index) | TBBS_DISABLED);
    }
    GetToolBarCtrl().SendMessage(TB_SETMAXTEXTROWS, 1);
    SetSizes(CSize(84, 28), CSize(16, 16));
    GetToolBarCtrl().SetImageList(&icons);
    GetToolBarCtrl().SetDisabledImageList(&disabledIcons);
    return true;
}
