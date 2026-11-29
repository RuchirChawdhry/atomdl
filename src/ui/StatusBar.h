#pragma once
#include <afxwin.h>
#include <afxext.h>

class StatusBar final : public CStatusBar
{
public:
    bool CreateBar(CWnd* parent);
    void SetCounts(int total, int active);
    void SetSpeed(const wchar_t* speed);
};
