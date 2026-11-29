#include "MainFrame.h"
#include "../../resources/resource.h"
#include <algorithm>

BEGIN_MESSAGE_MAP(MainFrame, CFrameWnd)
    ON_WM_SIZE()
    ON_WM_CONTEXTMENU()
    ON_NOTIFY(TVN_SELCHANGED, IDC_CATEGORIES, &MainFrame::OnCategoryChanged)
    ON_NOTIFY(LVN_COLUMNCLICK, IDC_DOWNLOADS, &MainFrame::OnColumnClick)
    ON_COMMAND(ID_FILE_QUIT, &MainFrame::OnQuit)
    ON_COMMAND(ID_HELP_ABOUT, &MainFrame::OnAbout)
END_MESSAGE_MAP()

bool MainFrame::CreateControls()
{
    HMENU menu = ::LoadMenuW(AfxGetResourceHandle(), MAKEINTRESOURCEW(IDR_MAINMENU));
    if (menu == nullptr || !::SetMenu(GetSafeHwnd(), menu))
        return false;
    LoadAccelTable(MAKEINTRESOURCE(IDR_SHORTCUTS));
    if (!downloadToolbar.CreateBar(this))
        return false;
    if (!viewToolbar.CreateBar(this))
        return false;
    if (!statusBar.CreateBar(this))
        return false;
    if (!categories.CreateTree(this))
        return false;
    if (!divider.CreateDivider(this))
        return false;
    if (!downloads.CreateTable(this))
        return false;

    if (!progressBar.Create(WS_CHILD | WS_VISIBLE,
                            CRect(0, 0, 0, 0), this, 101))
        return false;
    progressBar.SetRange32(0, 100);

    RecalcLayout();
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
    LayoutContent();
}

void MainFrame::RecalcLayout(BOOL notify)
{
    CFrameWnd::RecalcLayout(notify);
    LayoutContent();
}

void MainFrame::LayoutContent()
{
    CRect area;
    RepositionBars(AFX_IDW_CONTROLBAR_FIRST, AFX_IDW_CONTROLBAR_LAST, 0,
                   reposQuery, &area);
    const int width = area.Width();
    const int height = area.Height();
    const bool showSidebar = categories.GetSafeHwnd() != nullptr &&
        (categories.GetStyle() & WS_VISIBLE) != 0;
    const int sidebar = showSidebar ? (std::min)(sidebarWidth, (std::max)(0, width - 160)) : 0;
    const int gap = showSidebar ? 5 : 0;
    if (divider.GetSafeHwnd() != nullptr)
        divider.MoveWindow(area.left + sidebar, area.top, gap, (std::max)(0, height - 30));
    if (categories.GetSafeHwnd() != nullptr)
        categories.MoveWindow(area.left, area.top, sidebar, (std::max)(0, height - 30));
    if (downloads.GetSafeHwnd() != nullptr)
        downloads.MoveWindow(area.left + sidebar + gap, area.top, (std::max)(0, width - sidebar - gap), (std::max)(0, height - 30));
    if (progressBar.GetSafeHwnd() != nullptr)
        progressBar.MoveWindow(area.left + 8, area.top + (std::max)(0, height - 22),
                               (std::max)(0, width - 16), 16);
}

void MainFrame::OnQuit()
{
    SendMessage(WM_CLOSE);
}

void MainFrame::OnAbout()
{
    AfxMessageBox(L"AtomDL 0.2\nExperimental Windows-native download manager.");
}

void MainFrame::ResizeSidebar(int width)
{
    sidebarWidth = (std::max)(100, width);
    LayoutContent();
}

void MainFrame::OnColumnClick(NMHDR* header, LRESULT* result)
{
    const NMLISTVIEW* change = reinterpret_cast<NMLISTVIEW*>(header);
    downloads.SortBy(change->iSubItem);
    *result = 0;
}

void MainFrame::OnCategoryChanged(NMHDR*, LRESULT* result)
{
    if (downloads.GetSafeHwnd() != nullptr)
        downloads.SetCategory(categories.Selected());
    *result = 0;
}

void MainFrame::OnContextMenu(CWnd* window, CPoint point)
{
    if (window == nullptr || window->GetSafeHwnd() != downloads.GetSafeHwnd() ||
        downloads.GetSelectedCount() == 0)
        return;
    if (point.x == -1 && point.y == -1)
    {
        const int row = downloads.GetNextItem(-1, LVNI_SELECTED);
        CRect bounds;
        downloads.GetItemRect(row, &bounds, LVIR_BOUNDS);
        point = bounds.CenterPoint();
        downloads.ClientToScreen(&point);
    }

    CMenu popup;
    popup.CreatePopupMenu();
    popup.AppendMenu(MF_STRING | MF_GRAYED, ID_DOWNLOAD_START, L"Start");
    popup.AppendMenu(MF_STRING | MF_GRAYED, ID_DOWNLOAD_PAUSE, L"Pause");
    popup.AppendMenu(MF_STRING | MF_GRAYED, ID_DOWNLOAD_STOP, L"Stop");
    popup.AppendMenu(MF_STRING | MF_GRAYED, ID_DOWNLOAD_RETRY, L"Retry");
    popup.AppendMenu(MF_SEPARATOR);
    popup.AppendMenu(MF_STRING | MF_GRAYED, ID_DOWNLOAD_REMOVE, L"Remove");
    popup.AppendMenu(MF_STRING | MF_GRAYED, ID_DOWNLOAD_OPEN, L"Open file");
    popup.AppendMenu(MF_STRING | MF_GRAYED, ID_DOWNLOAD_FOLDER, L"Open containing folder");
    popup.TrackPopupMenu(TPM_LEFTALIGN | TPM_RIGHTBUTTON, point.x, point.y, this);
}

BOOL MainFrame::PreTranslateMessage(MSG* message)
{
    if (message->message == WM_KEYDOWN && message->wParam == VK_F6 &&
        (::GetKeyState(VK_CONTROL) & 0x8000) == 0)
    {
        if (::GetFocus() == categories.GetSafeHwnd() || !categories.IsWindowVisible())
            downloads.SetFocus();
        else
            categories.SetFocus();
        return TRUE;
    }
    return CFrameWnd::PreTranslateMessage(message);
}
