// Checks the embedded atlas against what GDI rasterizes right now, face by face and bit by bit.
// The Vita build has no way to see its own text, so this is the test that the PC and Vita agree.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "font_atlas.h"

namespace {

const int kPx[3] = {12, 14, 16};

struct GdiFont {
    HDC dc = nullptr;
    HFONT font = nullptr;
    HBITMAP bitmap = nullptr;
    void* bits = nullptr;
    int cellW = 0, cellH = 0;
    ~GdiFont() {
        if (dc) DeleteDC(dc);
        if (font) DeleteObject(font);
        if (bitmap) DeleteObject(bitmap);
    }
};

GdiFont* makeFont(int px, int style) {
    GdiFont* f = new GdiFont();
    std::wstring face = L"Tahoma";
    f->font = CreateFontW(-px, 0, 0, 0, (style & 1) ? FW_BOLD : FW_NORMAL, (style & 2) ? TRUE : FALSE, FALSE, FALSE,
                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY,
                          DEFAULT_PITCH | FF_SWISS, face.c_str());
    f->dc = CreateCompatibleDC(nullptr);
    SelectObject(f->dc, f->font);
    f->cellW = px * 3;
    f->cellH = px * 2;
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = f->cellW;
    bi.bmiHeader.biHeight = -f->cellH;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    f->bitmap = CreateDIBSection(f->dc, &bi, DIB_RGB_COLORS, &f->bits, nullptr, 0);
    SelectObject(f->dc, f->bitmap);
    SetBkMode(f->dc, OPAQUE);
    SetBkColor(f->dc, RGB(0, 0, 0));
    SetTextColor(f->dc, RGB(255, 255, 255));
    SetTextAlign(f->dc, TA_TOP | TA_LEFT);
    return f;
}

} // namespace

int main() {
    int failures = 0;
    for (int style = 0; style < 4; ++style) {
        for (int size = 0; size < 3; ++size) {
            const int px = kPx[size];
            const popatlas::Face* face = popatlas::face(px, style);
            if (!face) {
                std::printf("FAIL no atlas face px=%d style=%d\n", px, style);
                ++failures;
                continue;
            }
            GdiFont* gdi = makeFont(px, style);
            TEXTMETRICW tm = {};
            GetTextMetricsW(gdi->dc, &tm);
            if (face->height != tm.tmHeight || face->ascent != tm.tmAscent) {
                std::printf("FAIL px=%d style=%d metrics %d/%d vs %d/%d\n", px, style, face->height, face->ascent, tm.tmHeight,
                            tm.tmAscent);
                ++failures;
            }
            for (int c = 0x20; c <= 0xFF; ++c) {
                const wchar_t wc = static_cast<wchar_t>(c);
                SIZE sz = {};
                GetTextExtentPoint32W(gdi->dc, &wc, 1, &sz);
                const int advance = sz.cx < gdi->cellW ? sz.cx : gdi->cellW;
                if (face->advance[c] != advance) {
                    std::printf("FAIL px=%d style=%d char=%02x advance %d vs %d\n", px, style, c, face->advance[c], advance);
                    ++failures;
                }
                int cw = 0, stride = 0;
                const unsigned char* bits = nullptr;
                if (!popatlas::glyph(*face, static_cast<char16_t>(c), cw, bits, stride)) {
                    std::printf("FAIL px=%d style=%d char=%02x missing glyph\n", px, style, c);
                    ++failures;
                    continue;
                }
                std::memset(gdi->bits, 0, static_cast<std::size_t>(gdi->cellW) * gdi->cellH * 4);
                TextOutW(gdi->dc, 0, 0, &wc, 1);
                GdiFlush();
                const int expectCw = (advance + tm.tmHeight / 2 + 1) < gdi->cellW ? (advance + tm.tmHeight / 2 + 1) : gdi->cellW;
                if (cw != expectCw) {
                    std::printf("FAIL px=%d style=%d char=%02x cw %d vs %d\n", px, style, c, cw, expectCw);
                    ++failures;
                }
                const std::uint32_t* pixels = static_cast<const std::uint32_t*>(gdi->bits);
                for (int y = 0; y < face->height && y < gdi->cellH && failures < 5; ++y)
                    for (int x = 0; x < cw; ++x) {
                        const bool expect = (pixels[y * gdi->cellW + x] & 0xff) > 127;
                        const bool got = (bits[static_cast<std::size_t>(y) * stride + (x >> 3)] & (0x80u >> (x & 7))) != 0;
                        if (expect != got) {
                            std::printf("FAIL px=%d style=%d char=%02x bit %d,%d\n", px, style, c, x, y);
                            ++failures;
                            break;
                        }
                    }
            }
            delete gdi;
        }
    }
    if (failures)
        std::printf("atlas check: %d failures\n", failures);
    else
        std::printf("atlas check: ok, 12 faces x 224 glyphs match GDI\n");
    return failures ? 1 : 0;
}
