#include "MainFrame.h"
#include "../ui/DemoRecords.h"
#include "../ui/CatalogDisplay.h"
#include "../ui/AddUrlDialog.h"
#include "../../resources/resource.h"
#include <algorithm>
#include <uxtheme.h>

BEGIN_MESSAGE_MAP(MainFrame, CFrameWnd)
    ON_WM_SIZE()
    ON_COMMAND_RANGE(ID_VIEW_DOWNLOAD_TOOLBAR, ID_VIEW_CATEGORIES, &MainFrame::OnToggleBar)
    ON_UPDATE_COMMAND_UI_RANGE(ID_VIEW_DOWNLOAD_TOOLBAR, ID_VIEW_CATEGORIES, &MainFrame::OnUpdateBar)
    ON_COMMAND(ID_VIEW_REFRESH, &MainFrame::OnRefresh)
    ON_COMMAND(ID_VIEW_COLUMNS, &MainFrame::OnColumns)
    ON_COMMAND(ID_ADD_URL, &MainFrame::OnAddUrl)
    ON_COMMAND(ID_DOWNLOAD_REMOVE, &MainFrame::OnRemove)
    ON_UPDATE_COMMAND_UI_RANGE(ID_ADD_URL, ID_DOWNLOAD_FOLDER, &MainFrame::OnUpdateBackend)
    ON_UPDATE_COMMAND_UI(ID_TOOLS_SETTINGS, &MainFrame::OnUpdateBackend)
    ON_WM_CONTEXTMENU()
    ON_NOTIFY(TVN_SELCHANGED, IDC_CATEGORIES, &MainFrame::OnCategoryChanged)
    ON_NOTIFY(LVN_COLUMNCLICK, IDC_DOWNLOADS, &MainFrame::OnColumnClick)
    ON_COMMAND(ID_FILE_QUIT, &MainFrame::OnQuit)
    ON_COMMAND(ID_HELP_ABOUT, &MainFrame::OnAbout)
END_MESSAGE_MAP()

bool MainFrame::CreateControls(bool demonstration)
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
    if (!categoryCaption.Create(L"Categories", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
                                CRect(0, 0, 0, 0), this, IDC_CATEGORY_CAPTION))
        return false;
    if (!categories.CreateTree(this))
        return false;
    if (!divider.CreateDivider(this))
        return false;
    if (!downloads.CreateTable(this))
        return false;

    statusBar.ShowProgress(demonstration);
    ApplySystemAppearance();

    if (demonstration)
        downloads.SetRecords(DemoRecords());
    statusBar.SetCounts(downloads.RecordCount(), downloads.ActiveCount());
    RecalcLayout();
    return true;
}

void MainFrame::ApplyProgress(std::uint32_t progress)
{
    downloads.ApplyProgress(progress);
    statusBar.SetProgress(static_cast<int>(progress));
    statusBar.SetCounts(downloads.RecordCount(), downloads.ActiveCount());
}

bool MainFrame::HasProgress(std::uint32_t progress) const
{
    return downloads.HasProgress(progress) &&
           statusBar.GetProgress() == static_cast<int>(progress);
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
        divider.MoveWindow(area.left + sidebar, area.top, gap, (std::max)(0, height));
    const int captionHeight = showSidebar ? (std::min)(24, (std::max)(0, height)) : 0;
    if (categoryCaption.GetSafeHwnd() != nullptr)
        categoryCaption.MoveWindow(area.left + 7, area.top, (std::max)(0, sidebar - 7), captionHeight);
    if (categories.GetSafeHwnd() != nullptr)
        categories.MoveWindow(area.left, area.top + captionHeight, sidebar,
                              (std::max)(0, height - captionHeight));
    if (downloads.GetSafeHwnd() != nullptr)
        downloads.MoveWindow(area.left + sidebar + gap, area.top, (std::max)(0, width - sidebar - gap), (std::max)(0, height));
    if (statusBar.GetSafeHwnd() != nullptr)
        statusBar.LayoutProgress();
}

void MainFrame::OnQuit()
{
    SendMessage(WM_CLOSE);
}

void MainFrame::OnAbout()
{
    AfxMessageBox(L"AtomDL 0.3.0\nExperimental Windows-native download manager.");
}

void MainFrame::ResizeSidebar(int width)
{
    sidebarWidth = (std::max)(100, width);
    LayoutContent();
}

void MainFrame::OnColumnClick(NMHDR* header, LRESULT* result)
{
    const NMLISTVIEW* change = reinterpret_cast<NMLISTVIEW*>(header);
    const int column = change->iSubItem;
    ipc::CatalogOrder order = ipc::CatalogOrder::Primary;
    if (!storageSlot.empty())
    {
        switch (column)
        {
        case 1: order = ipc::CatalogOrder::TotalBytes; break;
        case 2: order = ipc::CatalogOrder::DownloadedBytes; break;
        case 7: order = ipc::CatalogOrder::DateAdded; break;
        default: break;
        }
    }
    const bool native = order != ipc::CatalogOrder::Primary;
    downloads.SortBy(column, native);
    if (!storageSlot.empty())
    {
        catalogQuery.order = order;
        catalogQuery.descending = native && !downloads.Ascending();
        receivingCatalog = false;
        RequestCatalog();
    }
    *result = 0;
}

void MainFrame::OnCategoryChanged(NMHDR*, LRESULT* result)
{
    if (!storageSlot.empty())
    {
        catalogQuery.status = static_cast<std::uint8_t>(categories.Selected());
        receivingCatalog = false;
        RequestCatalog();
    }
    else if (downloads.GetSafeHwnd() != nullptr)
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
    popup.AppendMenu(MF_STRING | (storageSlot.empty() ? MF_GRAYED : MF_ENABLED), ID_DOWNLOAD_REMOVE, L"Remove");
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

CWnd* MainFrame::BarForCommand(UINT id)
{
    switch (id)
    {
    case ID_VIEW_DOWNLOAD_TOOLBAR: return &downloadToolbar;
    case ID_VIEW_VIEW_TOOLBAR: return &viewToolbar;
    case ID_VIEW_STATUS: return &statusBar;
    default: return &categories;
    }
}

void MainFrame::OnToggleBar(UINT id)
{
    CWnd* bar = BarForCommand(id);
    const bool show = (bar->GetStyle() & WS_VISIBLE) == 0;
    if (id == ID_VIEW_CATEGORIES)
    {
        categoryCaption.ShowWindow(show ? SW_SHOW : SW_HIDE);
        categories.ShowWindow(show ? SW_SHOW : SW_HIDE);
        divider.ShowWindow(show ? SW_SHOW : SW_HIDE);
        if (!show)
            downloads.SetFocus();
        RecalcLayout();
    }
    else
        ShowControlBar(static_cast<CControlBar*>(bar), show, FALSE);
}

void MainFrame::OnUpdateBar(CCmdUI* command)
{
    command->Enable(TRUE);
    command->SetCheck((BarForCommand(command->m_nID)->GetStyle() & WS_VISIBLE) != 0);
}

void MainFrame::OnRefresh()
{
    if (!storageSlot.empty())
        RequestCatalog();
    else
        downloads.Refresh();
}

void MainFrame::OnColumns()
{
    CHeaderCtrl* header = downloads.GetHeaderCtrl();
    const int count = header->GetItemCount();
    CMenu popup;
    popup.CreatePopupMenu();
    for (int i = 1; i < count; ++i)
    {
        wchar_t label[64]{};
        HDITEM item{};
        item.mask = HDI_TEXT;
        item.pszText = label;
        item.cchTextMax = _countof(label);
        header->GetItem(i, &item);
        popup.AppendMenu(MF_STRING | (downloads.GetColumnWidth(i) ? MF_CHECKED : MF_UNCHECKED),
                         1 + i, label);
    }
    CPoint point;
    ::GetCursorPos(&point);
    const UINT selection = static_cast<UINT>(::TrackPopupMenu(popup.GetSafeHmenu(),
        TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN, point.x, point.y, 0, GetSafeHwnd(), nullptr));
    if (selection != 0)
    {
        const int column = static_cast<int>(selection - 1);
        downloads.ToggleColumn(column);
    }
}

void MainFrame::OnUpdateBackend(CCmdUI* command)
{
    const bool connected = !storageSlot.empty();
    command->Enable(connected && (command->m_nID == ID_ADD_URL ||
        (command->m_nID == ID_DOWNLOAD_REMOVE && downloads.GetSelectedCount() != 0)));
}

void MainFrame::InsertCatalogRecord(const storage::DownloadRecord& record)
{
    ipc::StorageCommand command;
    command.operation = ipc::StorageOp::Insert;
    command.record = record;
    SendStorage(command);
}

void MainFrame::OnAddUrl()
{
    if (storageSlot.empty())
        return;
    AddUrlDialog dialog(this);
    if (dialog.DoModal() == IDOK)
        InsertCatalogRecord(dialog.Record());
}

void MainFrame::OnRemove()
{
    if (storageSlot.empty())
        return;
    std::vector<std::int32_t> ids;
    POSITION position = downloads.GetFirstSelectedItemPosition();
    while (position)
        ids.push_back(static_cast<std::int32_t>(downloads.GetItemData(
            downloads.GetNextSelectedItem(position))));
    for (const std::int32_t id : ids)
    {
        ipc::StorageCommand command;
        command.operation = ipc::StorageOp::Delete;
        command.id = id;
        SendStorage(command);
    }
}

bool MainFrame::TestInterface()
{
    if (::GetMenuItemCount(::GetMenu(GetSafeHwnd())) != 5 ||
        downloadToolbar.GetToolBarCtrl().GetButtonCount() != 7 ||
        viewToolbar.GetToolBarCtrl().GetButtonCount() != 4 ||
        categories.GetCount() != 7 || downloads.GetHeaderCtrl()->GetItemCount() != 9 ||
        downloads.GetItemCount() != 7)
        return false;
    downloads.SortBy(1);
    if (downloads.GetItemText(0, 0) != L"sample.bin")
        return false;
    downloads.SortBy(1);
    if (downloads.GetItemText(0, 0) != L"windows-sdk.iso")
        return false;

    HTREEITEM root = categories.GetRootItem();
    HTREEITEM item = categories.GetChildItem(root);
    for (int i = 1; i < static_cast<int>(Category::Completed); ++i)
        item = categories.GetNextSiblingItem(item);
    categories.SelectItem(item);
    if (downloads.GetItemCount() != 2)
        return false;
    categories.SelectItem(root);
    if (downloads.GetItemCount() != 7)
        return false;
    OnToggleBar(ID_VIEW_CATEGORIES);
    const bool hidden = (categories.GetStyle() & WS_VISIBLE) == 0;
    OnToggleBar(ID_VIEW_CATEGORIES);
    return hidden && (categories.GetStyle() & WS_VISIBLE) != 0;
}

void MainFrame::ApplySystemAppearance()
{
    NONCLIENTMETRICSW metrics{sizeof(metrics)};
    if (::SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0))
    {
        systemFont.CreateFontIndirect(&metrics.lfMessageFont);
        CWnd* controls[] = {&downloads, downloads.GetHeaderCtrl(), &categories, &categoryCaption,
                           &downloadToolbar, &viewToolbar, &statusBar};
        for (CWnd* control : controls)
            control->SetFont(&systemFont, TRUE);
    }

    ::SetWindowTheme(downloads.GetSafeHwnd(), L"Explorer", nullptr);
    ::SetWindowTheme(categories.GetSafeHwnd(), L"Explorer", nullptr);
    categories.SetItemHeight(MulDiv(22, static_cast<int>(GetDpiForWindow(GetSafeHwnd())), 96));
}

void MainFrame::ConnectCatalog(const std::wstring& slot)
{
    storageSlot = slot;
    RequestCatalog();
}

void MainFrame::SendStorage(const ipc::StorageCommand& command)
{
    try
    {
        ipc::Send(storageSlot.c_str(), ipc::Encode(command));
    }
    catch (const std::exception& error)
    {
        const CStringA detail(error.what());
        statusBar.SetPaneText(0, CString(detail));
    }
}

void MainFrame::RequestCatalog()
{
    ipc::StorageCommand command;
    command.query = catalogQuery;
    SendStorage(command);
}

void MainFrame::ApplyCatalogEvent(const ipc::CatalogEvent& event)
{
    if (event.type == ipc::CatalogEventType::Error)
    {
        receivingCatalog = false;
        statusBar.SetPaneText(0, event.error.c_str());
        return;
    }
    if (event.query != catalogQuery)
        return;
    switch (event.type)
    {
    case ipc::CatalogEventType::Begin:
        incoming.clear();
        incomingTotal = event.total;
        incomingActive = event.active;
        receivingCatalog = true;
        break;
    case ipc::CatalogEventType::Record:
        if (receivingCatalog)
            incoming.push_back(DisplayRecord(event.record));
        break;
    case ipc::CatalogEventType::End:
        if (receivingCatalog)
        {
            downloads.SetCatalog(std::move(incoming));
            statusBar.SetCounts(static_cast<int>(incomingTotal), static_cast<int>(incomingActive));
            statusBar.SetPaneText(0, L"Ready");
            receivingCatalog = false;
        }
        break;
    default: break;
    }
}

int MainFrame::AdvanceCatalogTest()
{
    const int count = downloads.GetItemCount();
    const HTREEITEM root = categories.GetRootItem();
    const HTREEITEM queued = categories.GetChildItem(root);
    switch (catalogTestStage++)
    {
    case 0:
    {
        if (count != 2 || downloads.GetItemText(0, 0) != L"seed.zip" ||
            downloads.GetItemText(1, 0) != L"finished.zip")
            return -1;
        const std::optional<storage::DownloadRecord> record =
            CatalogRecordFromUrl(L"https://example.com/path/new.zip?token=123");
        if (!record || record->filename != L"new.zip" || record->totalBytes ||
            CatalogRecordFromUrl(L"ftp://example.com/file").has_value())
            return -1;
        InsertCatalogRecord(*record);
        return 0;
    }
    case 1:
        if (count != 3 || downloads.GetItemText(2, 0) != L"new.zip" ||
            downloads.GetItemData(2) <= 2)
            return -1;
        catalogTestNewId = downloads.GetItemData(2);
        categories.SelectItem(queued);
        return 0;
    case 2:
    {
        if (count != 2 || downloads.GetItemData(0) != 1 || downloads.GetItemData(1) != catalogTestNewId)
            return -1;
        NMLISTVIEW change{};
        change.iSubItem = 7;
        LRESULT result = 0;
        OnColumnClick(&change.hdr, &result);
        return 0;
    }
    case 3:
    {
        if (count != 2 || downloads.GetItemData(0) != 1 || downloads.GetItemData(1) != catalogTestNewId)
            return -1;
        NMLISTVIEW change{};
        change.iSubItem = 7;
        LRESULT result = 0;
        OnColumnClick(&change.hdr, &result);
        return 0;
    }
    case 4:
        if (count != 2 || downloads.GetItemData(0) != catalogTestNewId || downloads.GetItemData(1) != 1)
            return -1;
        downloads.SetItemState(0, LVIS_SELECTED, LVIS_SELECTED);
        OnRemove();
        return 0;
    case 5:
        if (count != 1 || downloads.GetItemData(0) != 1)
            return -1;
        categories.SelectItem(root);
        return 0;
    case 6:
        return count == 2 && downloads.GetItemData(0) == 2 &&
            downloads.GetItemData(1) == 1 ? 1 : -1;
    default:
        return -1;
    }
}
