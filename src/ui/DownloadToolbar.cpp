#include "DownloadToolbar.h"
#include "../../resources/resource.h"
#include <afxcmn.h>
#include <commctrl.h>

bool DownloadToolbar::CreateBar(CWnd* parent)
{
    if (!CreateEx(parent, TBSTYLE_FLAT | TBSTYLE_LIST,
                  WS_CHILD | WS_VISIBLE | CBRS_TOP | CBRS_TOOLTIPS |
                  CBRS_FLYBY | CBRS_SIZE_FIXED, CRect(0, 0, 0, 0), ID_BAR_DOWNLOAD))
        return false;

    const UINT ids[] = {ID_ADD_URL, ID_DOWNLOAD_START, ID_DOWNLOAD_PAUSE,
        ID_DOWNLOAD_STOP, ID_DOWNLOAD_RETRY, ID_DOWNLOAD_REMOVE, ID_DOWNLOAD_FOLDER};
    const wchar_t* labels[] = {L"Add URL", L"Start", L"Pause", L"Stop",
        L"Retry", L"Remove", L"Open folder"};

    if (!SetButtons(ids, _countof(ids)))
        return false;
    GetToolBarCtrl().SendMessage(TB_LOADIMAGES, IDB_STD_SMALL_COLOR,
                                  reinterpret_cast<LPARAM>(HINST_COMMCTRL));
    const int images[] = {STD_FILENEW, I_IMAGENONE, I_IMAGENONE,
        I_IMAGENONE, STD_REDOW, STD_DELETE, STD_FILEOPEN};
    for (int index = 0; index < static_cast<int>(_countof(ids)); ++index)
    {
        SetButtonInfo(index, ids[index], TBBS_BUTTON | TBBS_DISABLED, images[index]);
        SetButtonText(index, labels[index]);
    }
    GetToolBarCtrl().SendMessage(TB_SETMAXTEXTROWS, 1);
    SetSizes(CSize(112, 30), CSize(16, 16));
    return true;
}
