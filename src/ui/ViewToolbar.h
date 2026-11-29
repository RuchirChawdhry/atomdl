#pragma once
#include <afxwin.h>
#include <afxext.h>

class ViewToolbar final : public CToolBar
{
public:
    bool CreateBar(CWnd* parent);
};
