#pragma once
#include <afxwin.h>
#include <afxstatusbar.h>
#include <afxcmn.h>

class StatusBar final : public CMFCStatusBar
{
public:
    bool CreateBar(CWnd* parent);
    void SetCounts(int total, int active);
    void SetSpeed(const wchar_t* speed);
    void SetProgress(int value);
    int GetProgress() const;
    void ShowProgress(bool show);
    void LayoutProgress();

protected:
    afx_msg void OnSize(UINT type, int width, int height);
    DECLARE_MESSAGE_MAP()

private:
    CProgressCtrl progress;
};
