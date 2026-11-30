#pragma once
#include <afxwin.h>
#include <afxext.h>
#include <afxcmn.h>

class DownloadToolbar final : public CToolBar
{
public:
    bool CreateBar(CWnd* parent);
private:
    CImageList icons;
    CImageList disabledIcons;
};
