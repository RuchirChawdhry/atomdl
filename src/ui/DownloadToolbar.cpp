#include "DownloadToolbar.h"
#include "../../resources/resource.h"
#include <afxcmn.h>
#include "NativeIcons.h"

bool DownloadToolbar::CreateBar(CWnd* parent)
{
    if (!CreateEx(parent, TBSTYLE_FLAT,
                  WS_CHILD | WS_VISIBLE | CBRS_TOP | CBRS_TOOLTIPS |
                  CBRS_FLYBY | CBRS_SIZE_FIXED, CRect(0, 0, 0, 0), ID_BAR_DOWNLOAD))
        return false;
    const UINT commands[] = {ID_ADD_URL, ID_DOWNLOAD_START, ID_DOWNLOAD_PAUSE, ID_DOWNLOAD_STOP, ID_DOWNLOAD_RETRY, ID_DOWNLOAD_REMOVE, ID_DOWNLOAD_FOLDER};
    const wchar_t glyphs[] = {L'\uE71B', L'\uE768', L'\uE769', L'\uE71A', L'\uE895', L'\uE74D', L'\uE838'};
    if (!SetButtons(commands, _countof(commands)) ||
        !ui::CreateGlyphImages(icons, glyphs, 24, GetSysColor(COLOR_BTNTEXT)) ||
        !ui::CreateGlyphImages(disabledIcons, glyphs, 24, GetSysColor(COLOR_GRAYTEXT)))
        return false;

    const wchar_t* labels[] = {L"Add URL", L"Start", L"Pause", L"Stop", L"Retry", L"Remove", L"Open folder"};
    for (int index = 0; index < static_cast<int>(_countof(labels)); ++index)
    {
        SetButtonText(index, labels[index]);
        SetButtonStyle(index, GetButtonStyle(index) | TBBS_DISABLED);
    }
    GetToolBarCtrl().SendMessage(TB_SETMAXTEXTROWS, 1);
    SetSizes(CSize(76, 50), CSize(24, 24));
    GetToolBarCtrl().SetImageList(&icons);
    GetToolBarCtrl().SetDisabledImageList(&disabledIcons);
    return true;
}
