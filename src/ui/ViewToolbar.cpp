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
    SetLockedSizes(CSize(23, 22), CSize(16, 16), TRUE);
    const UINT commands[] = {ID_VIEW_CATEGORIES, ID_VIEW_COLUMNS, ID_VIEW_REFRESH, ID_TOOLS_SETTINGS};
    const ui::NativeIcon sources[] = {{SIID_FOLDER}, {SIID_AUTOLIST}, {SIID_NETWORKCONNECT}, {SIID_SETTINGS}};
    if (!ui::CreateToolbarImages(*GetLockedImages(), sources, 16) ||
        !SetButtons(commands, _countof(commands)))
        return false;
    SetGrayDisabledButtons(TRUE);
    const wchar_t* labels[] = {L"Categories", L"Columns", L"Refresh", L"Settings"};
    for (UINT index = 0; index < _countof(labels); ++index)
        SetToolBarBtnText(index, labels[index], TRUE, TRUE);
    // The locked button size is the image cell, not the finished labelled button.
    // MFC measures the text and adds the required width or height itself.
    EnableTextLabels(FALSE);
    AdjustLayout();
    SetPaneStyle(GetPaneStyle() | CBRS_TOOLTIPS | CBRS_FLYBY | CBRS_SIZE_DYNAMIC);
    EnableDocking(CBRS_ALIGN_TOP);
    return true;
}
