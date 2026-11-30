#pragma once
#include <afxwin.h>
#include <afxtoolbar.h>

class DownloadToolbar final : public CMFCToolBar
{
public:
    bool CreateBar(CWnd* parent);
};
