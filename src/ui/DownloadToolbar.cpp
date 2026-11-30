#include "DownloadToolbar.h"
#include "../../resources/resource.h"

bool DownloadToolbar::CreateBar(CWnd* parent)
{
    if (!CreateEx(parent, TBSTYLE_FLAT,
                  WS_CHILD | WS_VISIBLE | CBRS_TOP | CBRS_TOOLTIPS |
                  CBRS_FLYBY | CBRS_SIZE_DYNAMIC, CRect(1, 1, 1, 1), ID_BAR_DOWNLOAD) ||
        !LoadToolBar(IDR_DOWNLOAD_TOOLBAR, 0, 0, TRUE))
        return false;
    SetLockedSizes(CSize(31, 30), CSize(24, 24));
    const wchar_t* labels[] = {L"Add URL", L"Start", L"Pause", L"Stop", L"Retry", L"Remove", L"Open folder"};
    for (UINT index = 0; index < _countof(labels); ++index)
        SetToolBarBtnText(index, labels[index], TRUE, TRUE);
    // The locked button size is the image cell, not the finished labelled button.
    // MFC measures the text and adds the required width or height itself.
    EnableTextLabels(TRUE);
    AdjustLayout();
    SetPaneStyle(GetPaneStyle() | CBRS_TOOLTIPS | CBRS_FLYBY | CBRS_SIZE_DYNAMIC);
    EnableDocking(CBRS_ALIGN_TOP);
    return true;
}
