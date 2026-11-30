#pragma once
#include <afxwin.h>
#include <afxcmn.h>
#include <afxtoolbarimages.h>
#include <shellapi.h>
#include <span>

namespace ui
{
// A named Shell stock icon, or a system module resource with a stock fallback.
// Resource IDs are positive; extraction uses their negative resource index.
struct NativeIcon
{
    SHSTOCKICONID stock;
    const wchar_t* module = nullptr;
    int resource = 0;
    // True for an explicitly researched zero-based module icon index.
    bool byIndex = false;
};

HICON LoadNativeIcon(const NativeIcon& source, int size);
bool CreateNativeImages(CImageList& images, std::span<const NativeIcon> sources, int size);
bool CreateToolbarImages(CMFCToolBarImages& images, std::span<const NativeIcon> sources, int size);
}
