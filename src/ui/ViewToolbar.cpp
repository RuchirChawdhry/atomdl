#include "ViewToolbar.h"
#include "../../resources/resource.h"

bool ViewToolbar::CreateBar(CWnd* parent)
{
    if (!CreateEx(parent, TBSTYLE_FLAT,
                  WS_CHILD | WS_VISIBLE | CBRS_TOP | CBRS_TOOLTIPS |
                  CBRS_FLYBY | CBRS_SIZE_DYNAMIC, CRect(1, 1, 1, 1), ID_BAR_VIEW) ||
        !LoadToolBar(IDR_VIEW_TOOLBAR, 0, 0, TRUE))
        return false;
    SetLockedSizes(CSize(72, 26), CSize(16, 16));
    const wchar_t* labels[] = {L"Categories", L"Columns", L"Refresh", L"Settings"};
    for (UINT index = 0; index < _countof(labels); ++index)
        SetToolBarBtnText(index, labels[index], TRUE, TRUE);
    SetPaneStyle(GetPaneStyle() | CBRS_TOOLTIPS | CBRS_FLYBY | CBRS_SIZE_DYNAMIC);
    EnableDocking(CBRS_ALIGN_TOP);
    return true;
}
