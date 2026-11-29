#include "MainFrame.h"
#include <algorithm>

BEGIN_MESSAGE_MAP(MainFrame, CFrameWnd)
    ON_WM_SIZE()
END_MESSAGE_MAP()

bool MainFrame::CreateControls()
{
    if (!downloads.CreateTable(this))
        return false;

    if (!progressBar.Create(WS_CHILD | WS_VISIBLE,
                            CRect(0, 0, 0, 0), this, 101))
        return false;
    progressBar.SetRange32(0, 100);

    CRect client;
    GetClientRect(&client);
    OnSize(SIZE_RESTORED, client.Width(), client.Height());
    return true;
}

void MainFrame::ApplyProgress(std::uint32_t progress)
{
    downloads.ApplyProgress(progress);
    progressBar.SetPos(static_cast<int>(progress));
}

bool MainFrame::HasProgress(std::uint32_t progress) const
{
    return downloads.HasProgress(progress) &&
           progressBar.GetPos() == static_cast<int>(progress);
}

void MainFrame::OnSize(UINT type, int width, int height)
{
    CFrameWnd::OnSize(type, width, height);
    if (downloads.GetSafeHwnd() != nullptr)
        downloads.MoveWindow(0, 0, width, (std::max)(0, height - 30));
    if (progressBar.GetSafeHwnd() != nullptr)
        progressBar.MoveWindow(8, (std::max)(0, height - 22),
                               (std::max)(0, width - 16), 16);
}
