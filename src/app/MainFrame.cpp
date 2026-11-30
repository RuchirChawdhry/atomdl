#include "MainFrame.h"
#include <afxvisualmanagervs2008.h>
#include <afxtoolbarbutton.h>
#include <afxpopupmenu.h>
#include <afxdockingmanager.h>
#include "../ipc/StateNotice.h"
#include "../ipc/DatagramMailbox.h"
#include "../ui/DemoRecords.h"
#include "../ui/CatalogDisplay.h"
#include "../ui/AddUrlDialog.h"
#include "../ui/DownloadDestination.h"
#include "../../resources/resource.h"
#include <algorithm>
#include <cstring>
#include <uxtheme.h>
#include <shellapi.h>
#include <shlobj.h>
#include <filesystem>

BEGIN_MESSAGE_MAP(MainFrame, CFrameWndEx)
    ON_WM_SIZE()
    ON_WM_DESTROY()
    ON_COMMAND_RANGE(ID_VIEW_DOWNLOAD_TOOLBAR, ID_VIEW_CATEGORIES, &MainFrame::OnToggleBar)
    ON_UPDATE_COMMAND_UI_RANGE(ID_VIEW_DOWNLOAD_TOOLBAR, ID_VIEW_CATEGORIES, &MainFrame::OnUpdateBar)
    ON_COMMAND(ID_VIEW_REFRESH, &MainFrame::OnRefresh)
    ON_COMMAND(ID_VIEW_COLUMNS, &MainFrame::OnColumns)
    ON_COMMAND(ID_DOWNLOAD_START, &MainFrame::OnStart)
    ON_COMMAND(ID_DOWNLOAD_PAUSE, &MainFrame::OnPause)
    ON_COMMAND(ID_DOWNLOAD_STOP, &MainFrame::OnStop)
    ON_COMMAND(ID_DOWNLOAD_RETRY, &MainFrame::OnRetry)
    ON_COMMAND(ID_DOWNLOAD_OPEN, &MainFrame::OnOpenFile)
    ON_COMMAND(ID_DOWNLOAD_FOLDER, &MainFrame::OnOpenFolder)
    ON_COMMAND(ID_DOWNLOAD_PROPERTIES, &MainFrame::OnProperties)
    ON_UPDATE_COMMAND_UI(ID_DOWNLOAD_PROPERTIES, &MainFrame::OnUpdateBackend)
    ON_COMMAND_RANGE(ID_BITS_PRIORITY_FOREGROUND, ID_BITS_PRIORITY_LOW, &MainFrame::OnPriority)
    ON_UPDATE_COMMAND_UI_RANGE(ID_BITS_PRIORITY_FOREGROUND, ID_BITS_PRIORITY_LOW, &MainFrame::OnUpdatePriority)
    ON_COMMAND(ID_ADD_URL, &MainFrame::OnAddUrl)
    ON_COMMAND(ID_DOWNLOAD_REMOVE, &MainFrame::OnRemove)
    ON_UPDATE_COMMAND_UI_RANGE(ID_ADD_URL, ID_DOWNLOAD_FOLDER, &MainFrame::OnUpdateBackend)
    ON_UPDATE_COMMAND_UI(ID_TOOLS_SETTINGS, &MainFrame::OnUpdateBackend)
    ON_WM_CONTEXTMENU()
    ON_NOTIFY(LVN_ITEMCHANGED, IDC_DOWNLOADS, &MainFrame::OnSelectionChanged)
    ON_NOTIFY(TVN_SELCHANGED, IDC_CATEGORIES, &MainFrame::OnCategoryChanged)
    ON_NOTIFY(LVN_COLUMNCLICK, IDC_DOWNLOADS, &MainFrame::OnColumnClick)
    ON_COMMAND(ID_FILE_QUIT, &MainFrame::OnQuit)
    ON_COMMAND(ID_HELP_ABOUT, &MainFrame::OnAbout)
    ON_COMMAND(ID_TRANSFER_INSPECTOR, &MainFrame::OnTransferInspector)
END_MESSAGE_MAP()

bool MainFrame::CreateControls(bool demonstration)
{
    const auto failed = [](const char* stage)
    {
        const HANDLE output = GetStdHandle(STD_ERROR_HANDLE);
        DWORD written = 0;
        WriteFile(output, stage, static_cast<DWORD>(strlen(stage)), &written, nullptr);
        WriteFile(output, "\n", 1, &written, nullptr);
        return false;
    };
    HMENU menu = ::LoadMenuW(AfxGetResourceHandle(), MAKEINTRESOURCEW(IDR_MAINMENU));
    if (menu == nullptr || !::SetMenu(GetSafeHwnd(), menu))
        return failed("Load frame menu");
    // CMFCMenuBar attaches to CFrameWndEx and imports the frame menu.
    // MFC removes the unthemed HMENU from the nonclient area itself.
    if (!menuBar.Create(this, WS_CHILD | WS_VISIBLE | CBRS_TOP | CBRS_SIZE_DYNAMIC, AFX_IDW_MENUBAR))
        return failed("Create CMFCMenuBar");
    menuBar.SetDefaultMenuResId(IDR_MAINMENU);
    menuBar.SetRecentlyUsedMenus(FALSE);
    menuBar.SetPaneStyle(menuBar.GetPaneStyle() | CBRS_SIZE_DYNAMIC);
    menuBar.EnableDocking(CBRS_ALIGN_TOP);
    CMFCPopupMenu::SetForceMenuFocus(FALSE);
    LoadAccelTable(MAKEINTRESOURCE(IDR_SHORTCUTS));
    if (!downloadToolbar.CreateBar(this))
        return failed("Create download toolbar");
    if (!viewToolbar.CreateBar(this))
        return failed("Create view toolbar");
    if (!statusBar.CreateBar(this))
        return failed("Create status bar");
    EnableDocking(CBRS_ALIGN_TOP);
    DockPane(&menuBar);
    DockPane(&downloadToolbar);
    DockPane(&viewToolbar);
    if (!categoryCaption.Create(L"Categories", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
                                CRect(0, 0, 0, 0), this, IDC_CATEGORY_CAPTION))
        return failed("Create category caption");
    if (!categories.CreateTree(this))
        return failed("Create category tree");
    if (!divider.CreateDivider(this))
        return failed("Create divider");
    if (!downloads.CreateTable(this))
        return failed("Create download table");

    nativeProperties.Identify(GetSafeHwnd(), L"AtomDL.MainFrame");
    nativeProperties.Identify(menuBar.GetSafeHwnd(), L"AtomDL.MenuBar");
    nativeProperties.Identify(downloadToolbar.GetSafeHwnd(), L"AtomDL.DownloadToolbar");
    nativeProperties.Identify(viewToolbar.GetSafeHwnd(), L"AtomDL.ViewToolbar");
    nativeProperties.Identify(statusBar.GetSafeHwnd(), L"AtomDL.StatusBar");
    nativeProperties.Identify(categoryCaption.GetSafeHwnd(), L"AtomDL.CategoryCaption");
    nativeProperties.Identify(categories.GetSafeHwnd(), L"AtomDL.CategoryTree");
    nativeProperties.Identify(divider.GetSafeHwnd(), L"AtomDL.PaneDivider");
    nativeProperties.Identify(downloads.GetSafeHwnd(), L"AtomDL.DownloadList");
    nativeProperties.Identify(downloads.GetHeaderCtrl()->GetSafeHwnd(), L"AtomDL.DownloadHeader");

    nativeProperties.Set(GetSafeHwnd(), L"AtomDL.SchemaVersion", 4);
    nativeProperties.Set(GetSafeHwnd(), L"AtomDL.DemoMode", demonstration);
    nativeProperties.Set(GetSafeHwnd(), L"AtomDL.ProcessId", GetCurrentProcessId());
    statusBar.ShowProgress(demonstration);
    ApplySystemAppearance();

    if (demonstration)
        downloads.SetRecords(DemoRecords());
    statusBar.SetCounts(downloads.RecordCount(), downloads.ActiveCount());
    RecalcLayout();
    propertiesReady = true;
    if (!nativeProperties.Available())
        OutputDebugStringW(L"AtomDL: global atom introspection unavailable in this process.\n");
    PublishNativeState();
    return true;
}

void MainFrame::ApplyProgress(std::uint32_t progress)
{
    downloads.ApplyProgress(progress);
    statusBar.SetProgress(static_cast<int>(progress));
    statusBar.SetCounts(downloads.RecordCount(), downloads.ActiveCount());
    PublishNativeState();
}

bool MainFrame::HasProgress(std::uint32_t progress) const
{
    return downloads.HasProgress(progress) &&
           statusBar.GetProgress() == static_cast<int>(progress);
}

void MainFrame::OnSize(UINT type, int width, int height)
{
    CFrameWndEx::OnSize(type, width, height);
    LayoutContent();
}

void MainFrame::RecalcLayout(BOOL notify)
{
    CFrameWndEx::RecalcLayout(notify);
    LayoutContent();
}

void MainFrame::LayoutContent()
{
    CRect area = GetDockingManager()->GetClientAreaBounds();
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

void MainFrame::OnTransferInspector()
{
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    const auto inspector = std::filesystem::path(path).parent_path() / L"TransferInspector.exe";
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(GetSafeHwnd(), L"open", inspector.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
        AfxMessageBox(L"TransferInspector.exe is not available.");
}

void MainFrame::OnAbout()
{
    AfxMessageBox(L"AtomDL 0.6.6 (development)\nExperimental Windows-native download manager.");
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
    PublishNativeState();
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
    PublishNativeState();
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
    popup.AppendMenu(MF_STRING | (CanCommand(ID_DOWNLOAD_START) ? MF_ENABLED : MF_GRAYED), ID_DOWNLOAD_START, L"Start");
    popup.AppendMenu(MF_STRING | (CanCommand(ID_DOWNLOAD_PAUSE) ? MF_ENABLED : MF_GRAYED), ID_DOWNLOAD_PAUSE, L"Pause");
    popup.AppendMenu(MF_STRING | (CanCommand(ID_DOWNLOAD_STOP) ? MF_ENABLED : MF_GRAYED), ID_DOWNLOAD_STOP, L"Stop");
    popup.AppendMenu(MF_STRING | (CanCommand(ID_DOWNLOAD_RETRY) ? MF_ENABLED : MF_GRAYED), ID_DOWNLOAD_RETRY, L"Retry");
    CMenu priorities;
    priorities.CreatePopupMenu();
    const auto selected = SelectedRecord();
    const wchar_t* priorityNames[] = {L"Foreground", L"High", L"Normal", L"Low"};
    for (UINT i = 0; i < 4; ++i)
        priorities.AppendMenu(MF_STRING | (CanCommand(ID_BITS_PRIORITY_FOREGROUND + i) ? MF_ENABLED : MF_GRAYED) |
            (selected && selected->bitsPriority == i ? MF_CHECKED : MF_UNCHECKED),
            ID_BITS_PRIORITY_FOREGROUND + i, priorityNames[i]);
    popup.AppendMenu(MF_POPUP, reinterpret_cast<UINT_PTR>(priorities.Detach()), L"Priority");
    popup.AppendMenu(MF_SEPARATOR);
    popup.AppendMenu(MF_STRING | (CanCommand(ID_DOWNLOAD_REMOVE) ? MF_ENABLED : MF_GRAYED), ID_DOWNLOAD_REMOVE, L"Remove");
    popup.AppendMenu(MF_STRING | (CanCommand(ID_DOWNLOAD_OPEN) ? MF_ENABLED : MF_GRAYED), ID_DOWNLOAD_OPEN, L"Open file");
    popup.AppendMenu(MF_STRING | (CanCommand(ID_DOWNLOAD_FOLDER) ? MF_ENABLED : MF_GRAYED), ID_DOWNLOAD_FOLDER, L"Open containing folder");
    popup.AppendMenu(MF_SEPARATOR);
    popup.AppendMenu(MF_STRING | (CanCommand(ID_DOWNLOAD_PROPERTIES) ? MF_ENABLED : MF_GRAYED), ID_DOWNLOAD_PROPERTIES, L"Properties...");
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
    return CFrameWndEx::PreTranslateMessage(message);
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
    {
        ShowPane(static_cast<CBasePane*>(bar), show, FALSE, FALSE);
        RecalcLayout();
    }
    PublishNativeState();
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
    command->Enable(CanCommand(command->m_nID));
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
    const auto fail = [](const wchar_t* reason)
    {
        // GUI-subsystem executable: CTest captures the inherited stderr handle.
        HANDLE output = GetStdHandle(STD_ERROR_HANDLE);
        char message[256]{};
        const int length = WideCharToMultiByte(CP_UTF8, 0, reason, -1, message, sizeof(message), nullptr, nullptr);
        DWORD written = 0;
        if (length > 1) WriteFile(output, message, static_cast<DWORD>(length - 1), &written, nullptr);
        WriteFile(output, "\n", 1, &written, nullptr);
        return false;
    };
    // Verify the native image lists, not just the toolbar button counts.
    const auto validImages = [](CImageList* images, int count, int size)
    {
        if (!images || images->GetImageCount() != count) return false;
        int width = 0, height = 0;
        if (!ImageList_GetIconSize(images->GetSafeHandle(), &width, &height) ||
            width != size || height != size) return false;
        for (int index = 0; index < count; ++index)
        {
            HICON icon = images->ExtractIcon(index);
            if (!icon) return false;
            ICONINFO info{};
            const BOOL loaded = GetIconInfo(icon, &info);
            bool visible = false;
            if (loaded)
            {
                BITMAPINFO bitmap{};
                bitmap.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                bitmap.bmiHeader.biWidth = size;
                bitmap.bmiHeader.biHeight = -size;
                bitmap.bmiHeader.biPlanes = 1;
                bitmap.bmiHeader.biBitCount = 32;
                bitmap.bmiHeader.biCompression = BI_RGB;
                std::vector<DWORD> pixels(static_cast<std::size_t>(size) * size);
                HDC dc = CreateCompatibleDC(nullptr);
                if (GetDIBits(dc, info.hbmColor, 0, size, pixels.data(), &bitmap, DIB_RGB_COLORS) == size)
                    for (const DWORD pixel : pixels)
                        visible |= (pixel >> 24) != 0;
                DeleteDC(dc);
                DeleteObject(info.hbmColor);
                DeleteObject(info.hbmMask);
            }
            DestroyIcon(icon);
            if (!visible) return false;
        }
        return true;
    };
    // Classic toolbars are icon-only, with compact command cells and separators.
    const auto validToolbar = [](CMFCToolBar& bar, int count, int separators)
    {
        if (bar.AreTextLabels() || bar.GetCount() != count)
            return false;
        const CSize image = bar.GetLockedImageSize();
        const CSize cell = bar.GetButtonSize();
        if (image.cx != 16 || image.cy != 16 ||
            cell.cx > 26 || cell.cy > 26)
            return false;
        int seenSeparators = 0;
        for (int index = 0; index < count; ++index)
        {
            const CMFCToolBarButton* button = bar.GetButton(index);
            if (button->m_nStyle & TBBS_SEPARATOR)
            {
                ++seenSeparators;
                continue;
            }
            if (!button->m_bImage || button->m_bText ||
                button->m_bTextBelow || button->m_strText.IsEmpty())
                return false;
            const CRect bounds = button->Rect();
            if (bounds.Width() < 16 || bounds.Height() < 16 ||
                bounds.Width() > 30 || bounds.Height() > 30)
                return false;
        }
        return seenSeparators == separators;
    };
    // The internal MFC image well is a device-dependent bitmap. Its pixel
    // representation is not a portable test of the original HICON alpha.
    // Validate image dimensions, indices, and the actual extracted icons.
    const auto validWell = [&validImages](CMFCToolBar& bar, int count)
    {
        auto* images = bar.GetLockedImages();
        const SIZE dimensions = images->GetImageSize();
        if (images->GetCount() != count || dimensions.cx != 16 ||
            dimensions.cy != 16 || images->GetBitsPerPixel() != 32)
            return false;
        CImageList extracted;
        if (!extracted.Create(16, 16, ILC_COLOR32 | ILC_MASK, count, 1))
            return false;
        for (int index = 0; index < count; ++index)
        {
            HICON icon = images->ExtractIcon(index);
            if (!icon) return false;
            const int added = extracted.Add(icon);
            DestroyIcon(icon);
            if (added != index) return false;
        }
        return validImages(&extracted, count, 16);
    };
    if (!validWell(downloadToolbar, 7))
        return fail(L"Download toolbar native icon well");
    if (!validWell(viewToolbar, 4))
        return fail(L"View toolbar native icon well");
    if (!validToolbar(downloadToolbar, 9, 2))
        return fail(L"Download toolbar button layout");
    if (!validToolbar(viewToolbar, 5, 1))
        return fail(L"View toolbar button layout");
    if (!CMFCVisualManager::GetInstance()->IsKindOf(RUNTIME_CLASS(CMFCVisualManagerVS2008)) ||
        !downloadToolbar.IsLocked() || !viewToolbar.IsLocked() ||
        downloadToolbar.GetLockedImageSize() != CSize(16, 16) ||
        viewToolbar.GetLockedImageSize() != CSize(16, 16) ||
        !validImages(categories.GetImageList(TVSIL_NORMAL), 7, 16))
        return fail(L"Visual manager, locked size or category image list");
    if (GetMenuBar() != &menuBar || ::GetMenu(GetSafeHwnd()) != nullptr ||
        menuBar.GetCount() != 5 || ::GetMenuItemCount(menuBar.GetHMenu()) != 5 ||
        downloadToolbar.GetCount() != 9 ||
        viewToolbar.GetCount() != 5 ||
        categories.GetCount() != 7 || downloads.GetHeaderCtrl()->GetItemCount() != 10 ||
        downloads.GetItemCount() != 7)
        return fail(L"Menu, toolbar, category or download counts");
    downloads.SortBy(1);
    if (downloads.GetItemText(0, 0) != L"sample.bin")
        return fail(L"Ascending sort");
    downloads.SortBy(1);
    if (downloads.GetItemText(0, 0) != L"windows-sdk.iso")
        return fail(L"Descending sort");

    HTREEITEM root = categories.GetRootItem();
    HTREEITEM item = categories.GetChildItem(root);
    for (int i = 1; i < static_cast<int>(Category::Completed); ++i)
        item = categories.GetNextSiblingItem(item);
    categories.SelectItem(item);
    if (downloads.GetItemCount() != 2)
        return fail(L"Completed category filter");
    categories.SelectItem(root);
    if (downloads.GetItemCount() != 7)
        return fail(L"Root category filter");
    OnToggleBar(ID_VIEW_CATEGORIES);
    const bool hidden = (categories.GetStyle() & WS_VISIBLE) == 0;
    OnToggleBar(ID_VIEW_CATEGORIES);
    return (hidden && (categories.GetStyle() & WS_VISIBLE) != 0) || fail(L"Sidebar visibility");
}

void MainFrame::ApplySystemAppearance()
{
    const UINT dpi = GetDpiForWindow(GetSafeHwnd());
    LOGFONTW font{};
    font.lfHeight = -MulDiv(9, static_cast<int>(dpi), 72);
    wcscpy_s(font.lfFaceName, L"Tahoma");
    systemFont.CreateFontIndirect(&font);
    CWnd* controls[] = {&downloads, downloads.GetHeaderCtrl(), &categories, &categoryCaption};
    for (CWnd* control : controls)
        control->SetFont(&systemFont, TRUE);

    // Use classic common-control chrome rather than the modern Explorer theme.
    ::SetWindowTheme(downloads.GetSafeHwnd(), L"", L"");
    ::SetWindowTheme(downloads.GetHeaderCtrl()->GetSafeHwnd(), L"", L"");
    ::SetWindowTheme(categories.GetSafeHwnd(), L"", L"");
    categories.ModifyStyleEx(0, WS_EX_CLIENTEDGE, SWP_FRAMECHANGED);
    downloads.ModifyStyleEx(0, WS_EX_CLIENTEDGE, SWP_FRAMECHANGED);
    categories.ModifyStyle(0, TVS_HASLINES);
    categories.SetItemHeight(MulDiv(18, static_cast<int>(dpi), 96));
}

void MainFrame::ConnectCatalog(const std::wstring& slot, bool enableBits)
{
    storageSlot = slot;
    storageSender.emplace(slot.c_str());
    bitsEnabled = enableBits;
    RequestCatalog();
}

void MainFrame::SendStorage(const ipc::StorageCommand& command)
{
    storageSender->Write(ipc::Encode(command));
}

void MainFrame::RequestCatalog()
{
    ipc::StorageCommand command;
    command.query = catalogQuery;
    SendStorage(command);
}

void MainFrame::ApplyCatalogEvent(const ipc::CatalogEvent& event)
{
    if (event.type == ipc::CatalogEventType::Properties)
    {
        ShowProperties(event.error);
        return;
    }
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
        incomingRecords.clear();
        incomingTotal = event.total;
        incomingActive = event.active;
        receivingCatalog = true;
        break;
    case ipc::CatalogEventType::Record:
        if (receivingCatalog)
        {
            incoming.push_back(FormatCatalogRecord(event.record));
            incomingRecords.insert_or_assign(event.record.id, event.record);
        }
        break;
    case ipc::CatalogEventType::Changed:
        catalogRecords.insert_or_assign(event.record.id, event.record);
        downloads.UpdateCatalogRecord(FormatCatalogRecord(event.record));
        UpdateTransferSpeed();
        break;
    case ipc::CatalogEventType::End:
        if (receivingCatalog)
        {
            catalogRecords = std::move(incomingRecords);
            downloads.SetCatalog(std::move(incoming));
            statusBar.SetCounts(static_cast<int>(incomingTotal), static_cast<int>(incomingActive));
            statusBar.SetPaneText(0, L"Ready");
            UpdateTransferSpeed();
            receivingCatalog = false;
        }
        break;
    default: break;
    }
    PublishNativeState();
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

std::optional<storage::DownloadRecord> MainFrame::SelectedRecord() const
{
    if (downloads.GetSelectedCount() != 1) return std::nullopt;
    const int row = downloads.GetNextItem(-1, LVNI_SELECTED);
    const auto found = catalogRecords.find(static_cast<std::int32_t>(downloads.GetItemData(row)));
    return found == catalogRecords.end() ? std::nullopt : std::optional<storage::DownloadRecord>(found->second);
}

bool MainFrame::CanCommand(UINT id) const
{
    if (storageSlot.empty()) return false;
    if (id == ID_ADD_URL) return true;
    if (id == ID_DOWNLOAD_REMOVE)
    {
        POSITION position = downloads.GetFirstSelectedItemPosition();
        if (!position) return false;
        while (position)
        {
            const auto found = catalogRecords.find(static_cast<std::int32_t>(
                downloads.GetItemData(downloads.GetNextSelectedItem(position))));
            if (found != catalogRecords.end() &&
                (found->second.bitsJobId || (found->second.engine == transfer::Engine::WinHttp && found->second.dateStarted)) &&
                found->second.status != DownloadStatus::Completed && found->second.status != DownloadStatus::Cancelled)
                return false;
        }
        return true;
    }
    if (!bitsEnabled) return false;
    const auto record = SelectedRecord();
    if (!record) return false;
    if (record->engine == transfer::Engine::WinHttp)
    {
        switch (id)
        {
        case ID_DOWNLOAD_START: return record->status == DownloadStatus::Queued || record->status == DownloadStatus::Paused;
        case ID_DOWNLOAD_PAUSE: return record->status == DownloadStatus::Downloading;
        case ID_DOWNLOAD_STOP: return record->status == DownloadStatus::Downloading || record->status == DownloadStatus::Paused ||
            record->status == DownloadStatus::Failed;
        case ID_DOWNLOAD_RETRY: return (record->status == DownloadStatus::Failed || record->status == DownloadStatus::Cancelled) &&
            !record->destinationPath.empty();
        case ID_DOWNLOAD_PROPERTIES: return true;
        case ID_DOWNLOAD_OPEN:
        case ID_DOWNLOAD_FOLDER: return record->status == DownloadStatus::Completed && !record->destinationPath.empty();
        default: return false;
        }
    }
    if (id == ID_DOWNLOAD_START)
        return (!record->bitsJobId && !record->dateStarted && record->status == DownloadStatus::Queued) ||
            (record->bitsJobId && record->status == DownloadStatus::Paused);
    if (id == ID_DOWNLOAD_PAUSE)
        return record->bitsJobId && (record->status == DownloadStatus::Downloading ||
            record->status == DownloadStatus::Queued) && record->bitsState != BG_JOB_STATE_TRANSFERRED;
    if (id == ID_DOWNLOAD_STOP)
        return record->bitsJobId && record->status != DownloadStatus::Completed &&
            record->status != DownloadStatus::Cancelled && record->bitsState != BG_JOB_STATE_TRANSFERRED;
    if (id >= ID_BITS_PRIORITY_FOREGROUND && id <= ID_BITS_PRIORITY_LOW)
        return record->bitsJobId && record->status != DownloadStatus::Completed &&
            record->status != DownloadStatus::Cancelled && record->bitsState != BG_JOB_STATE_TRANSFERRED;
    if (id == ID_DOWNLOAD_PROPERTIES) return true;
    if (id == ID_DOWNLOAD_OPEN || id == ID_DOWNLOAD_FOLDER)
        return record->status == DownloadStatus::Completed && !record->destinationPath.empty();
    if (id == ID_DOWNLOAD_RETRY)
        return (record->status == DownloadStatus::Failed || record->status == DownloadStatus::Cancelled) &&
            !record->destinationPath.empty();
    return false;
}

void MainFrame::OnStart()
{
    if (!CanCommand(ID_DOWNLOAD_START)) return;
    storage::DownloadRecord record = *SelectedRecord();
    if (record.bitsJobId || (record.engine == transfer::Engine::WinHttp && record.status == DownloadStatus::Paused))
    {
        SendSelected(ipc::StorageOp::ResumeBits);
        return;
    }
    try
    {
        const auto destination = SelectDownloadDestination(GetSafeHwnd(), record.filename, record.destinationPath);
        if (!destination) return;
        record.destinationPath = *destination;
        ipc::StorageCommand command;
        command.operation = ipc::StorageOp::StartBits;
        command.record = record;
        SendStorage(command);
    }
    catch (const std::exception& error)
    {
        const CStringA detail(error.what());
        statusBar.SetPaneText(0, CString(detail));
    }
}

void MainFrame::SendSelected(ipc::StorageOp operation)
{
    const auto record = SelectedRecord();
    if (!record) return;
    ipc::StorageCommand command;
    command.operation = operation;
    command.id = record->id;
    SendStorage(command);
}
void MainFrame::OnPause()
{
    if (CanCommand(ID_DOWNLOAD_PAUSE)) SendSelected(ipc::StorageOp::SuspendBits);
}

void MainFrame::OnStop()
{
    if (CanCommand(ID_DOWNLOAD_STOP)) SendSelected(ipc::StorageOp::CancelBits);
}
void MainFrame::OnRetry()
{
    if (CanCommand(ID_DOWNLOAD_RETRY)) SendSelected(ipc::StorageOp::RetryBits);
}

DownloadRecord MainFrame::FormatCatalogRecord(const storage::DownloadRecord& record)
{
    RateSample& sample = rates[record.id];
    if (record.status != DownloadStatus::Downloading)
        sample.rate = 0;
    else if (sample.timestamp != 0 && record.dateModified > sample.timestamp)
        sample.rate = record.downloadedBytes >= sample.bytes ?
            static_cast<double>(record.downloadedBytes - sample.bytes) * 10000000.0 /
                static_cast<double>(record.dateModified - sample.timestamp) : 0;
    sample.bytes = record.downloadedBytes;
    sample.timestamp = record.dateModified;
    return DisplayRecord(record, sample.rate);
}
void MainFrame::UpdateTransferSpeed()
{
    double rate = 0;
    for (const auto& [id, record] : catalogRecords)
        if (record.status == DownloadStatus::Downloading && rates.contains(id))
            rate += rates.at(id).rate;
    statusBar.SetSpeed(TransferRateText(rate));
}

void MainFrame::OnPriority(UINT id)
{
    if (!CanCommand(id)) return;
    ipc::StorageCommand command;
    command.operation = ipc::StorageOp::PriorityBits;
    command.id = SelectedRecord()->id;
    command.priority = static_cast<std::uint8_t>(id - ID_BITS_PRIORITY_FOREGROUND);
    SendStorage(command);
}
void MainFrame::OnUpdatePriority(CCmdUI* command)
{
    command->Enable(CanCommand(command->m_nID));
    const auto selected = SelectedRecord();
    command->SetCheck(selected && selected->bitsPriority == command->m_nID - ID_BITS_PRIORITY_FOREGROUND);
}

void MainFrame::OnOpenFile()
{
    if (!CanCommand(ID_DOWNLOAD_OPEN)) return;
    const auto selected = SelectedRecord();
    const HINSTANCE result = ShellExecuteW(GetSafeHwnd(), L"open", selected->destinationPath.c_str(),
        nullptr, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(result) <= 32)
        statusBar.SetPaneText(0, L"Could not open the completed file");
}
void MainFrame::OnOpenFolder()
{
    if (!CanCommand(ID_DOWNLOAD_FOLDER)) return;
    const auto selected = SelectedRecord();
    PIDLIST_ABSOLUTE item = ILCreateFromPathW(selected->destinationPath.c_str());
    if (!item)
    {
        statusBar.SetPaneText(0, L"Completed file not found");
        return;
    }
    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const HRESULT result = SHOpenFolderAndSelectItems(item, 0, nullptr, 0);
    ILFree(item);
    if (SUCCEEDED(initialized)) CoUninitialize();
    if (FAILED(result)) statusBar.SetPaneText(0, L"Could not open containing folder");
}

namespace
{
class BitsPropertiesDialog final : public CDialog
{
public:
    BitsPropertiesDialog(CWnd* parent, const std::wstring& details)
        : CDialog(IDD_BITS_PROPERTIES, parent), details(details) {}
protected:
    BOOL OnInitDialog() override
    {
        CDialog::OnInitDialog();
        SetDlgItemText(IDC_BITS_DETAILS, details.c_str());
        return TRUE;
    }
private:
    std::wstring details;
};
}
void MainFrame::ShowProperties(const std::wstring& details)
{
    BitsPropertiesDialog dialog(this, details);
    dialog.DoModal();
}
void MainFrame::OnProperties()
{
    if (!CanCommand(ID_DOWNLOAD_PROPERTIES)) return;
    const auto record = SelectedRecord();
    if (record->bitsJobId && record->status != DownloadStatus::Completed &&
        record->status != DownloadStatus::Cancelled)
    {
        SendSelected(ipc::StorageOp::InspectBits);
        return;
    }
    std::wstring text = L"Filename: " + record->filename + L"\r\nURL: " + record->url +
        L"\r\nDestination: " + record->destinationPath + L"\r\nBytes transferred: " +
        std::to_wstring(record->downloadedBytes);
    text += L"\r\nEngine: " + std::wstring(record->engine == transfer::Engine::WinHttp ? L"WinHTTP" : L"BITS");
    if (record->engine == transfer::Engine::WinHttp)
    {
        text += L"\r\nSegments: " + std::to_wstring(record->winHttpSegments) + L"\r\nBandwidth cap (bytes/s; 0 unlimited): " + std::to_wstring(record->winHttpBytesPerSecond);
        ShowProperties(text);
        return;
    }
    if (record->bitsJobId)
    {
        wchar_t guid[40]{};
        StringFromGUID2(*record->bitsJobId, guid, 40);
        text += L"\r\nHistorical BITS job GUID: ";
        text += guid;
    }
    text += L"\r\nLast native state: " + (record->bitsState ?
        std::to_wstring(*record->bitsState) : std::wstring(L"Not assigned"));
    text += L"\r\nLive job properties are available only while a BITS job exists.";
    ShowProperties(text);
}

void MainFrame::OnDestroy()
{
    propertiesReady = false;
    nativeProperties.Clear();
    CFrameWndEx::OnDestroy();
}

void MainFrame::OnSelectionChanged(NMHDR* header, LRESULT* result)
{
    const auto* change = reinterpret_cast<const NMLISTVIEW*>(header);
    if ((change->uChanged & LVIF_STATE) && ((change->uOldState ^ change->uNewState) & LVIS_SELECTED))
        PublishNativeState();
    *result = 0;
}
void MainFrame::PublishNativeState()
{
    if (!propertiesReady || !nativeProperties.Available()) return;
    const HWND window = GetSafeHwnd();
    const int selected = downloads.GetNextItem(-1, LVNI_SELECTED);
    const ULONG_PTR id = selected < 0 || storageSlot.empty() ? 0 : downloads.GetItemData(selected);
    nativeProperties.Set(window, L"AtomDL.SelectedDownload", id);
    nativeProperties.Set(window, L"AtomDL.SelectionCount", downloads.GetSelectedCount());
    nativeProperties.Set(window, L"AtomDL.ActiveCategory", static_cast<ULONG_PTR>(categories.Selected()));
    nativeProperties.Set(window, L"AtomDL.SidebarVisible", (categories.GetStyle() & WS_VISIBLE) != 0);
    nativeProperties.Set(window, L"AtomDL.SortColumnPlusOne", static_cast<ULONG_PTR>(downloads.SortColumn() + 1));
    nativeProperties.Set(window, L"AtomDL.SortAscending", downloads.Ascending());
    nativeProperties.Set(window, L"AtomDL.ActiveTransfers", storageSlot.empty() ?
        static_cast<ULONG_PTR>(downloads.ActiveCount()) : incomingActive);
    nativeProperties.Set(window, L"AtomDL.VisibleRows", downloads.GetItemCount());
    ULONG_PTR bitsActive = 0, winHttpActive = 0;
    for (const auto& [id, record] : catalogRecords)
        if (record.status == DownloadStatus::Downloading)
        {
            if (record.engine == transfer::Engine::Bits) ++bitsActive;
            else ++winHttpActive;
        }
    nativeProperties.Set(window, L"AtomDL.BitsActive", bitsActive);
    nativeProperties.Set(window, L"AtomDL.WinHttpActive", winHttpActive);
    NotifyNativeState();
}

void MainFrame::NotifyNativeState()
{
    if (!stateObserver) return;
    const ipc::StateNotice notice{reinterpret_cast<ULONG_PTR>(GetSafeHwnd())};
    stateObserver->Write(std::as_bytes(std::span{&notice, 1}));
}

void MainFrame::PublishEndpoints()
{
    nativeProperties.Set(GetSafeHwnd(), L"AtomDL.EndpointFlags",
        1 | (storageSlot.empty() ? 0 : 2) | (bitsEnabled ? 4 : 0));
    NotifyNativeState();
}
