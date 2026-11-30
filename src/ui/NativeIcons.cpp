#include "NativeIcons.h"
#include <shlobj.h>
#include <string>

namespace ui
{
namespace
{
HICON Extract(const wchar_t* path, int index, int size)
{
    HICON icon = nullptr;
    return SUCCEEDED(SHDefExtractIconW(path, index, 0, &icon, nullptr, MAKELONG(size, size)))
        ? icon : nullptr;
}
}

HICON LoadNativeIcon(const NativeIcon& source, int size)
{
    if (source.module)
    {
        wchar_t system[MAX_PATH]{};
        GetSystemDirectoryW(system, _countof(system));
        const std::wstring path = std::wstring(system) + L"\\" + source.module;
        if (HICON icon = Extract(path.c_str(), source.byIndex ? source.resource : -source.resource, size))
            return icon;
    }

    // The Shell resolves the installed resource DLL/MUN for this Windows build.
    SHSTOCKICONINFO info{sizeof(info)};
    if (SUCCEEDED(SHGetStockIconInfo(source.stock, SHGSI_ICONLOCATION, &info)))
        if (HICON icon = Extract(info.szPath, info.iIcon, size))
            return icon;

    info = SHSTOCKICONINFO{sizeof(info)};
    if (SUCCEEDED(SHGetStockIconInfo(source.stock, SHGSI_ICON |
        (size == 16 ? SHGSI_SMALLICON : SHGSI_LARGEICON), &info)))
        return info.hIcon;
    return nullptr;
}

bool CreateNativeImages(CImageList& images, std::span<const NativeIcon> sources, int size)
{
    if (!images.Create(size, size, ILC_COLOR32 | ILC_MASK, static_cast<int>(sources.size()), 1))
        return false;
    for (const NativeIcon& source : sources)
    {
        const HICON icon = LoadNativeIcon(source, size);
        if (!icon) return false;
        const int index = images.Add(icon);
        DestroyIcon(icon);
        if (index < 0) return false;
    }
    return true;
}

bool CreateToolbarImages(CMFCToolBarImages& images, std::span<const NativeIcon> sources, int size)
{
    images.Clear();
    images.SetImageSize(CSize(size, size));
    images.SetTransparentColor(static_cast<COLORREF>(-1));
    for (const NativeIcon& source : sources)
    {
        const HICON icon = LoadNativeIcon(source, size);
        if (!icon) return false;
        // MFC's own 32-bit alpha-aware icon ingestion, not a bitmap resource.
        const int index = images.AddIcon(icon, TRUE);
        DestroyIcon(icon);
        if (index < 0) return false;
    }
    return true;
}
}
