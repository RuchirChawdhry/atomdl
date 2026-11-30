#include "DownloadList.h"
#include <shellapi.h>
#include <algorithm>
#include <numeric>
#include <utility>

namespace
{
constexpr int columnWidths[] = {190, 70, 90, 70, 72, 60, 100, 150, 250, 85};
}

bool DownloadList::CreateTable(CWnd* parent)
{
    if (!Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_SHAREIMAGELISTS,
                CRect(0, 0, 0, 0), parent, 100))
        return false;
    SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_HEADERDRAGDROP | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
    const wchar_t* labels[] = {L"Filename", L"Size", L"Downloaded", L"Progress",
        L"Speed", L"ETA", L"Status", L"Date added", L"URL", L"Engine"};
    for (int i = 0; i < static_cast<int>(_countof(labels)); ++i)
        InsertColumn(i, labels[i], i >= 1 && i <= 5 ? LVCFMT_RIGHT : LVCFMT_LEFT, (i < 7 || i == 9) ? columnWidths[i] : 0);
    SHFILEINFOW info{};
    const HIMAGELIST shellImages = reinterpret_cast<HIMAGELIST>(SHGetFileInfoW(
        L"file", FILE_ATTRIBUTE_NORMAL, &info, sizeof(info),
        SHGFI_SYSICONINDEX | SHGFI_SMALLICON | SHGFI_USEFILEATTRIBUTES));
    if (shellImages != nullptr)
        SetImageList(CImageList::FromHandle(shellImages), LVSIL_SMALL);

    return true;
}

void DownloadList::ApplyProgress(std::uint32_t progress)
{
    CString text;
    text.Format(L"%u%%", static_cast<unsigned int>(progress));
    if (records.empty())
        return;
    records[0].cells[3] = text;
    records[0].numeric[2] = progress;
    records[0].category = progress == 100 ? Category::Completed :
        progress == 0 ? Category::Queued : Category::Downloading;
    records[0].cells[6] = progress == 100 ? L"Completed" :
        progress == 0 ? L"Queued" : L"Downloading";
    Refresh();
}

bool DownloadList::HasProgress(std::uint32_t progress) const
{
    CString text;
    text.Format(L"%u%%", static_cast<unsigned int>(progress));
    for (int row = 0; row < GetItemCount(); ++row)
        if (GetItemData(row) == 0)
            return GetItemText(row, 3) == text;
    return false;
}

void DownloadList::SetRecords(std::vector<DownloadRecord> values)
{
    records = std::move(values);
    Refresh();
}

void DownloadList::SetCatalog(std::vector<DownloadRecord> values)
{
    catalog = true;
    SetRecords(std::move(values));
}

void DownloadList::SortBy(int column, bool native)
{
    nativeOrder = native;
    if (sortColumn == column)
        ascending = !ascending;
    else
    {
        sortColumn = column;
        ascending = true;
    }
    CHeaderCtrl* header = GetHeaderCtrl();
    for (int index = 0; index < header->GetItemCount(); ++index)
    {
        HDITEM item{};
        item.mask = HDI_FORMAT;
        header->GetItem(index, &item);
        item.fmt &= ~(HDF_SORTUP | HDF_SORTDOWN);
        if (index == sortColumn)
            item.fmt |= ascending ? HDF_SORTUP : HDF_SORTDOWN;
        header->SetItem(index, &item);
    }
    Refresh();
}

void DownloadList::Refresh()
{
    std::vector<std::size_t> order(records.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    if (sortColumn >= 0 && !nativeOrder)
        std::stable_sort(order.begin(), order.end(), [this](std::size_t a, std::size_t b)
        {
            const DownloadRecord& left = records[a];
            const DownloadRecord& right = records[b];
            int comparison = 0;
            if (sortColumn >= 1 && sortColumn <= 5)
            {
                const std::uint64_t x = left.numeric[sortColumn - 1];
                const std::uint64_t y = right.numeric[sortColumn - 1];
                comparison = x < y ? -1 : x > y ? 1 : 0;
            }
            else
                comparison = left.cells[sortColumn].CompareNoCase(right.cells[sortColumn]);
            return ascending ? comparison < 0 : comparison > 0;
        });

    std::vector<DWORD_PTR> selected;
    POSITION position = GetFirstSelectedItemPosition();
    while (position)
        selected.push_back(GetItemData(GetNextSelectedItem(position)));

    SetRedraw(FALSE);
    DeleteAllItems();
    for (const std::size_t index : order)
    {
        const DownloadRecord& record = records[index];
        if (category != Category::All && record.category != category)
            continue;
        SHFILEINFOW info{};
        SHGetFileInfoW(record.cells[0], FILE_ATTRIBUTE_NORMAL, &info, sizeof(info),
                       SHGFI_SYSICONINDEX | SHGFI_SMALLICON | SHGFI_USEFILEATTRIBUTES);
        const int row = InsertItem(GetItemCount(), record.cells[0], info.iIcon);
        const DWORD_PTR identity = catalog ? static_cast<DWORD_PTR>(record.id) : static_cast<DWORD_PTR>(index);
        SetItemData(row, identity);
        for (int column = 1; column < 10; ++column)
            SetItemText(row, column, record.cells[column]);
        if (std::find(selected.begin(), selected.end(), identity) != selected.end())
            SetItemState(row, LVIS_SELECTED, LVIS_SELECTED);
    }
    SetRedraw(TRUE);
    Invalidate();
}

int DownloadList::RecordCount() const
{
    return static_cast<int>(records.size());
}

int DownloadList::ActiveCount() const
{
    return static_cast<int>(std::count_if(records.begin(), records.end(),
        [](const DownloadRecord& record) { return record.category == Category::Downloading; }));
}

void DownloadList::SetCategory(Category value)
{
    category = value;
    Refresh();
}

void DownloadList::ToggleColumn(int column)
{
    SetColumnWidth(column, GetColumnWidth(column) ? 0 : columnWidths[column]);
}

void DownloadList::UpdateCatalogRecord(const DownloadRecord& record)
{
    const auto found = std::find_if(records.begin(), records.end(), [&record](const DownloadRecord& item)
        { return item.id == record.id; });
    if (found == records.end()) return;
    const bool reorder = sortColumn >= 0 && !nativeOrder &&
        (sortColumn >= 1 && sortColumn <= 5 ?
            found->numeric[sortColumn - 1] != record.numeric[sortColumn - 1] :
            found->cells[sortColumn] != record.cells[sortColumn]);
    *found = record;
    if (reorder)
    {
        Refresh();
        return;
    }
    LVFINDINFO info{};
    info.flags = LVFI_PARAM;
    info.lParam = static_cast<LPARAM>(record.id);
    const int row = FindItem(&info);
    if (row < 0) return;
    for (int column = 0; column < 10; ++column)
        if (GetItemText(row, column) != record.cells[column])
            SetItemText(row, column, record.cells[column]);
}
