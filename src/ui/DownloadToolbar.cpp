#include "DownloadToolbar.h"
#include "../../resources/resource.h"
#include "NativeIcons.h"

bool DownloadToolbar::CreateBar(CWnd* parent)
{
    if (!CreateEx(parent, TBSTYLE_FLAT,
                  WS_CHILD | WS_VISIBLE | CBRS_TOP | CBRS_TOOLTIPS |
                  CBRS_FLYBY | CBRS_SIZE_DYNAMIC, CRect(1, 1, 1, 1), ID_BAR_DOWNLOAD))
        return false;
    m_bLocked = TRUE;
    SetLockedSizes(CSize(39, 38), CSize(32, 32), TRUE);
    const UINT commands[] = {ID_ADD_URL, ID_DOWNLOAD_START, ID_DOWNLOAD_PAUSE, ID_DOWNLOAD_STOP, ID_DOWNLOAD_RETRY, ID_DOWNLOAD_REMOVE, ID_DOWNLOAD_FOLDER};
    const ui::NativeIcon sources[] = {{SIID_INTERNET}, {SIID_NETWORKCONNECT, L"shell32.dll", 25}, {SIID_SLOWFILE, L"shell32.dll", 26}, {SIID_ERROR, L"shell32.dll", 338}, {SIID_NETWORKCONNECT}, {SIID_DELETE}, {SIID_FOLDEROPEN}};
    if (!ui::CreateToolbarImages(*GetLockedImages(), sources, 32) ||
        !SetButtons(commands, _countof(commands)))
        return false;
    SetGrayDisabledButtons(TRUE);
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
