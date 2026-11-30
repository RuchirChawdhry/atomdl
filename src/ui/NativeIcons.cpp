#include "NativeIcons.h"
#include <algorithm>
#include <cstdint>
#include <vector>

namespace ui
{
namespace
{
HFONT SystemIconFont(HDC dc, int size)
{
    const wchar_t* faces[] = {L"Segoe Fluent Icons", L"Segoe MDL2 Assets"};
    for (const wchar_t* face : faces)
    {
        HFONT font = CreateFontW(-size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
        const HGDIOBJ previous = SelectObject(dc, font);
        wchar_t selected[LF_FACESIZE]{};
        GetTextFaceW(dc, LF_FACESIZE, selected);
        SelectObject(dc, previous);
        if (lstrcmpiW(selected, face) == 0)
            return font;
        DeleteObject(font);
    }
    return nullptr;
}

HICON GlyphIcon(HDC dc, wchar_t glyph, int size, COLORREF color)
{
    WORD index = 0;
    if (GetGlyphIndicesW(dc, &glyph, 1, &index, GGI_MARK_NONEXISTING_GLYPHS) == GDI_ERROR ||
        index == 0xFFFF)
        return nullptr;

    const MAT2 identity{{0, 1}, {0, 0}, {0, 0}, {0, 1}};
    GLYPHMETRICS metrics{};
    const DWORD bytes = GetGlyphOutlineW(dc, index, GGO_GRAY8_BITMAP | GGO_GLYPH_INDEX,
        &metrics, 0, nullptr, &identity);
    if (bytes == GDI_ERROR || bytes == 0)
        return nullptr;
    std::vector<BYTE> coverage(bytes);
    if (GetGlyphOutlineW(dc, index, GGO_GRAY8_BITMAP | GGO_GLYPH_INDEX,
        &metrics, bytes, coverage.data(), &identity) == GDI_ERROR)
        return nullptr;

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = size;
    info.bmiHeader.biHeight = -size;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap)
        return nullptr;
    auto* pixels = static_cast<std::uint32_t*>(bits);
    std::fill_n(pixels, size * size, 0U);
    const int width = static_cast<int>(metrics.gmBlackBoxX);
    const int height = static_cast<int>(metrics.gmBlackBoxY);
    const int stride = (width + 3) & ~3;
    const int left = (size - width) / 2;
    const int top = (size - height) / 2;
    const int maskStride = ((size + 15) / 16) * 2;
    std::vector<BYTE> mask(static_cast<std::size_t>(maskStride) * size, 0xff);
    for (int y = (std::max)(0, top); y < (std::min)(size, top + height); ++y)
        for (int x = (std::max)(0, left); x < (std::min)(size, left + width); ++x)
        {
            const unsigned alpha = coverage[(y - top) * stride + x - left] * 255U / 64U;
            const unsigned r = GetRValue(color) * alpha / 255U;
            const unsigned g = GetGValue(color) * alpha / 255U;
            const unsigned b = GetBValue(color) * alpha / 255U;
            pixels[y * size + x] = (alpha << 24) | (r << 16) | (g << 8) | b;
            if (alpha != 0)
                mask[(size - 1 - y) * maskStride + x / 8] &= static_cast<BYTE>(~(0x80U >> (x % 8)));
        }
    HBITMAP transparency = CreateBitmap(size, size, 1, 1, mask.data());
    ICONINFO iconInfo{TRUE, 0, 0, transparency, bitmap};
    HICON icon = CreateIconIndirect(&iconInfo);
    DeleteObject(transparency);
    DeleteObject(bitmap);
    return icon;
}
}

bool CreateGlyphImages(CImageList& images, std::span<const wchar_t> glyphs,
    int size, COLORREF color)
{
    if (!images.Create(size, size, ILC_COLOR32 | ILC_MASK, static_cast<int>(glyphs.size()), 1))
        return false;
    HDC dc = CreateCompatibleDC(nullptr);
    HFONT font = SystemIconFont(dc, size - 2);
    if (!font)
    {
        DeleteDC(dc);
        return false;
    }
    const HGDIOBJ previous = SelectObject(dc, font);
    bool complete = true;
    for (const wchar_t glyph : glyphs)
    {
        HICON icon = GlyphIcon(dc, glyph, size, color);
        const int index = icon ? images.Add(icon) : -1;
        if (icon) DestroyIcon(icon);
        if (index < 0)
        {
            complete = false;
            break;
        }
    }
    SelectObject(dc, previous);
    DeleteObject(font);
    DeleteDC(dc);
    return complete;
}
}
