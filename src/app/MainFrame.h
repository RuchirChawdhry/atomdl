#pragma once
#include <afxwin.h>
#include <afxcmn.h>
#include <cstdint>
#include "../ui/DownloadList.h"

class MainFrame final : public CFrameWnd
{
public:
    bool CreateControls();
    void ApplyProgress(std::uint32_t progress);
    bool HasProgress(std::uint32_t progress) const;

protected:
    afx_msg void OnQuit();
    afx_msg void OnAbout();
    afx_msg void OnSize(UINT type, int width, int height);
    DECLARE_MESSAGE_MAP()

private:
    DownloadList downloads;
    CProgressCtrl progressBar;
};
