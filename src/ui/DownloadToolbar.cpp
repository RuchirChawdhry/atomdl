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
    // Classic VS2008: native 16px icons, compact buttons, no text below.
    SetLockedSizes(CSize(23, 22), CSize(16, 16), TRUE);
    const UINT commands[] = {ID_ADD_URL, 0, ID_DOWNLOAD_START, ID_DOWNLOAD_PAUSE, ID_DOWNLOAD_STOP, ID_DOWNLOAD_RETRY, 0, ID_DOWNLOAD_REMOVE, ID_DOWNLOAD_FOLDER};
    const ui::NativeIcon sources[] = {{SIID_INTERNET}, {SIID_NETWORKCONNECT, L"mmcndmgr.dll", 8, true}, {SIID_SLOWFILE, L"mmcndmgr.dll", 74, true}, {SIID_ERROR, L"mmcndmgr.dll", 48, true}, {SIID_NETWORKCONNECT, L"mmcndmgr.dll", 77, true}, {SIID_DELETE}, {SIID_FOLDEROPEN}};
    if (!ui::CreateToolbarImages(*GetLockedImages(), sources, 16) ||
        !SetButtons(commands, _countof(commands)))
        return false;
    SetGrayDisabledButtons(TRUE);
    const wchar_t* labels[] = {L"Add URL", L"", L"Start", L"Pause", L"Stop", L"Retry", L"", L"Remove", L"Open folder"};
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
