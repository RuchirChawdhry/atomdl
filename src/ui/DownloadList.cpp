#include "DownloadList.h"
#include <shellapi.h>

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
    InsertItem(0, L"Mailslot experiment", 0);
    SetItemText(0, 3, L"0%");
    return true;
}

void DownloadList::ApplyProgress(std::uint32_t progress)
{
    CString text;
    text.Format(L"%u%%", static_cast<unsigned int>(progress));
    SetItemText(0, 3, text);
}

bool DownloadList::HasProgress(std::uint32_t progress) const
{
    CString text;
    text.Format(L"%u%%", static_cast<unsigned int>(progress));
    return GetItemText(0, 3) == text;
}
