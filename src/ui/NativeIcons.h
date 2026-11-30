#pragma once
#include <afxwin.h>
#include <afxcmn.h>
#include <span>

namespace ui
{
// Rasterize a glyph supplied by the installed Windows system icon font.
// No bundled artwork or font files; the controls draw the resulting image lists.
bool CreateGlyphImages(CImageList& images, std::span<const wchar_t> glyphs,
    int size, COLORREF color);
}
