#include "DownloadList.h"

bool DownloadList::CreateTable(CWnd* parent)
{
    if (!Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL,
                CRect(0, 0, 0, 0), parent, 100))
        return false;
    SetExtendedStyle(LVS_EX_FULLROWSELECT);
    InsertColumn(0, L"Filename", LVCFMT_LEFT, 320);
    InsertColumn(1, L"Progress", LVCFMT_RIGHT, 100);
    InsertItem(0, L"Mailslot experiment");
    SetItemText(0, 1, L"0%");
    return true;
}

void DownloadList::ApplyProgress(std::uint32_t progress)
{
    CString text;
    text.Format(L"%u%%", static_cast<unsigned int>(progress));
    SetItemText(0, 1, text);
}

bool DownloadList::HasProgress(std::uint32_t progress) const
{
    CString text;
    text.Format(L"%u%%", static_cast<unsigned int>(progress));
    return GetItemText(0, 1) == text;
}
