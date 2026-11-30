#pragma once
#include <afxwin.h>
#include <afxtoolbar.h>

class ViewToolbar final : public CMFCToolBar
{
public:
    bool CreateBar(CWnd* parent);
};
