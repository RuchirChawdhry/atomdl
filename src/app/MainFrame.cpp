#include "MainFrame.h"
#include <algorithm>

BEGIN_MESSAGE_MAP(MainFrame, CFrameWnd)
    ON_WM_SIZE()
END_MESSAGE_MAP()

bool MainFrame::CreateControls()
{
    if (!downloads.Create(WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL,
                          CRect(0, 0, 0, 0), this, 100))
        return false;
    downloads.SetExtendedStyle(LVS_EX_FULLROWSELECT);
    downloads.InsertColumn(0, L"Filename", LVCFMT_LEFT, 320);
    downloads.InsertColumn(1, L"Progress", LVCFMT_RIGHT, 100);
    downloads.InsertItem(0, L"Mailslot experiment");
    downloads.SetItemText(0, 1, L"0%");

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
    CString text;
    text.Format(L"%u%%", static_cast<unsigned int>(progress));
    downloads.SetItemText(0, 1, text);
    progressBar.SetPos(static_cast<int>(progress));
}

bool MainFrame::HasProgress(std::uint32_t progress) const
{
    CString text;
    text.Format(L"%u%%", static_cast<unsigned int>(progress));
    return downloads.GetItemText(0, 1) == text &&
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
