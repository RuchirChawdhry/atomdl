#include "DownloadList.h"
#include <shellapi.h>
#include <algorithm>
#include <numeric>
#include <utility>

bool DownloadList::CreateTable(CWnd* parent)
{
    if (!Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT,
                CRect(0, 0, 0, 0), parent, 100))
        return false;
    SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_HEADERDRAGDROP | LVS_EX_DOUBLEBUFFER);
    const wchar_t* labels[] = {L"Filename", L"Size", L"Downloaded", L"Progress",
        L"Speed", L"ETA", L"Status", L"Date added", L"URL"};
    const int widths[] = {280, 90, 100, 80, 100, 80, 110, 150, 250};
    for (int i = 0; i < static_cast<int>(_countof(labels)); ++i)
        InsertColumn(i, labels[i], i >= 1 && i <= 5 ? LVCFMT_RIGHT : LVCFMT_LEFT, widths[i]);
    icons.Create(16, 16, ILC_COLOR32 | ILC_MASK, 1, 1);
    SHSTOCKICONINFO info{sizeof(info)};
    if (SUCCEEDED(SHGetStockIconInfo(SIID_DOCNOASSOC, SHGSI_ICON | SHGSI_SMALLICON, &info)))
    {
        icons.Add(info.hIcon);
        DestroyIcon(info.hIcon);
    }
    SetImageList(&icons, LVSIL_SMALL);
    DownloadRecord sample;
    sample.cells[0] = L"Mailslot experiment";
    sample.cells[3] = L"0%";
    SetRecords({sample});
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

void DownloadList::SortBy(int column)
{
    if (sortColumn == column)
        ascending = !ascending;
    else
    {
        sortColumn = column;
        ascending = true;
    }
    Refresh();
}

void DownloadList::Refresh()
{
    std::vector<std::size_t> order(records.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    if (sortColumn >= 0)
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
        const int row = InsertItem(GetItemCount(), record.cells[0], 0);
        SetItemData(row, static_cast<DWORD_PTR>(index));
        for (int column = 1; column < 9; ++column)
            SetItemText(row, column, record.cells[column]);
        if (std::find(selected.begin(), selected.end(), index) != selected.end())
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
