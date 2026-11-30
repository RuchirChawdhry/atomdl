#include "ViewToolbar.h"
#include "../../resources/resource.h"
#include "NativeIcons.h"

bool ViewToolbar::CreateBar(CWnd* parent)
{
    if (!CreateEx(parent, TBSTYLE_FLAT,
                  WS_CHILD | WS_VISIBLE | CBRS_TOP | CBRS_TOOLTIPS |
                  CBRS_FLYBY | CBRS_SIZE_DYNAMIC, CRect(1, 1, 1, 1), ID_BAR_VIEW))
        return false;
    m_bLocked = TRUE;
    // Classic VS2008: native 16px icons, compact buttons, no text below.
    SetLockedSizes(CSize(23, 22), CSize(16, 16), TRUE);
    const UINT commands[] = {ID_VIEW_CATEGORIES, ID_VIEW_COLUMNS, ID_VIEW_REFRESH, 0, ID_TOOLS_SETTINGS};
    const ui::NativeIcon sources[] = {{SIID_FOLDER}, {SIID_AUTOLIST}, {SIID_NETWORKCONNECT, L"shell32.dll", 276}, {SIID_SETTINGS}};
    if (!ui::CreateToolbarImages(*GetLockedImages(), sources, 16) ||
        !SetButtons(commands, _countof(commands)))
        return false;
    SetGrayDisabledButtons(TRUE);
    const wchar_t* labels[] = {L"Categories", L"Columns", L"Refresh", L"", L"Settings"};
    for (int index = 0; index < static_cast<int>(_countof(commands)); ++index)
    {
        if (commands[index] == 0) continue;
        SetButtonText(index, labels[index]);
        SetToolBarBtnText(index, nullptr, FALSE, TRUE);
    }
    EnableTextLabels(FALSE);
    AdjustLayout();
    SetPaneStyle(GetPaneStyle() | CBRS_TOOLTIPS | CBRS_FLYBY | CBRS_SIZE_DYNAMIC);
    EnableDocking(CBRS_ALIGN_TOP);
    return true;
}
