#include "CategoryTree.h"
#include "../../resources/resource.h"
#include "NativeIcons.h"

bool CategoryTree::CreateTree(CWnd* parent)
{
    if (!Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS,
                CRect(0, 0, 0, 0), parent, IDC_CATEGORIES))
        return false;
    const wchar_t* labels[] = {L"All downloads", L"Queued", L"Downloading",
        L"Paused", L"Completed", L"Failed", L"Cancelled"};
    // MMC task symbols: clock, sync arrows and pause; Shell green check circle.
    // Indices are from the Windows native icon catalogs, not bundled artwork.
    const ui::NativeIcon sources[] = {
        {SIID_FOLDEROPEN},
        {SIID_SLOWFILE, L"mmcndmgr.dll", 69, true},
        {SIID_NETWORKCONNECT, L"mmcndmgr.dll", 77, true},
        {SIID_SLOWFILE, L"mmcndmgr.dll", 74, true},
        {SIID_INFO, L"shell32.dll", 173, true},
        {SIID_WARNING},
        {SIID_ERROR}
    };
    if (!ui::CreateNativeImages(icons, sources, 16))
        return false;
    SetImageList(&icons, TVSIL_NORMAL);
    HTREEITEM root = InsertItem(labels[0], 0, 0);
    SetItemData(root, static_cast<DWORD_PTR>(Category::All));
    for (int i = 1; i < static_cast<int>(_countof(labels)); ++i)
        SetItemData(InsertItem(labels[i], i, i, root), static_cast<DWORD_PTR>(i));
    Expand(root, TVE_EXPAND);
    SelectItem(root);
    return true;
}

Category CategoryTree::Selected() const
{
    HTREEITEM item = GetSelectedItem();
    return item ? static_cast<Category>(GetItemData(item)) : Category::All;
}
