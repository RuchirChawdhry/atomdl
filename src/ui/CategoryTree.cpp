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
    const ui::NativeIcon sources[] = {{SIID_FOLDEROPEN}, {SIID_SLOWFILE},
        {SIID_NETWORKCONNECT, L"shell32.dll", 25}, {SIID_SLOWFILE, L"shell32.dll", 26},
        {SIID_INFO}, {SIID_WARNING}, {SIID_ERROR}};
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
