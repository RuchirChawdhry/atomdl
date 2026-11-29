#include "CategoryTree.h"
#include "../../resources/resource.h"
#include <shellapi.h>

bool CategoryTree::CreateTree(CWnd* parent)
{
    if (!Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | TVS_HASLINES |
                TVS_LINESATROOT | TVS_HASBUTTONS | TVS_SHOWSELALWAYS,
                CRect(0, 0, 0, 0), parent, IDC_CATEGORIES))
        return false;
    const wchar_t* labels[] = {L"All downloads", L"Queued", L"Downloading",
        L"Paused", L"Completed", L"Failed", L"Cancelled"};
    icons.Create(16, 16, ILC_COLOR32 | ILC_MASK, 2, 1);
    const SHSTOCKICONID stock[] = {SIID_FOLDEROPEN, SIID_FOLDER};
    for (const SHSTOCKICONID id : stock)
    {
        SHSTOCKICONINFO info{sizeof(info)};
        if (SUCCEEDED(SHGetStockIconInfo(id, SHGSI_ICON | SHGSI_SMALLICON, &info)))
        {
            icons.Add(info.hIcon);
            DestroyIcon(info.hIcon);
        }
    }
    SetImageList(&icons, TVSIL_NORMAL);
    HTREEITEM root = InsertItem(labels[0], 0, 0);
    SetItemData(root, static_cast<DWORD_PTR>(Category::All));
    for (int i = 1; i < static_cast<int>(_countof(labels)); ++i)
        SetItemData(InsertItem(labels[i], 1, 1, root), static_cast<DWORD_PTR>(i));
    Expand(root, TVE_EXPAND);
    SelectItem(root);
    return true;
}

Category CategoryTree::Selected() const
{
    HTREEITEM item = GetSelectedItem();
    return item ? static_cast<Category>(GetItemData(item)) : Category::All;
}
