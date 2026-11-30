// Rasterizes the game's fonts with the same GDI calls midp.cpp makes on Windows and writes them as
// the atlas the PS Vita build draws from (sot/port/vita/font_atlas_data.cpp).
//
// The point is exact metrics: the Vita has no GDI, and text that measures differently would move
// menus and hints out of place. Same face, pixel sizes, quality and cell layout as midp.cpp's
// GdiFont, so an advance read from the atlas is what the Windows build reports.
//
// Usage: make_font_atlas <out.cpp>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace {

const char* const kFaceName = "Tahoma";
const int kPx[3] = {12, 14, 16}; // the sizes fontConfigure(12, 14, 16, "Tahoma") sets
constexpr int kFirst = 0x20, kLast = 0xFF;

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

struct Glyph {
    std::uint16_t ch = 0, cw = 0;
    std::vector<std::uint8_t> bits; // rows byte-aligned, (cw + 7) / 8 bytes each
};

struct FaceData {
    std::uint16_t px = 0;
    std::uint8_t style = 0;
    std::uint16_t height = 0, ascent = 0;
    std::uint8_t advance[256] = {};
    std::vector<Glyph> glyphs;
};

std::unique_ptr<GdiFont> makeFont(int px, int style) {
    auto f = std::make_unique<GdiFont>();
    std::wstring face(kFaceName, kFaceName + std::strlen(kFaceName));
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

FaceData rasterize(int px, int style) {
    FaceData out;
    out.px = static_cast<std::uint16_t>(px);
    out.style = static_cast<std::uint8_t>(style);
    std::unique_ptr<GdiFont> f = makeFont(px, style);
    TEXTMETRICW tm = {};
    GetTextMetricsW(f->dc, &tm);
    out.height = static_cast<std::uint16_t>(tm.tmHeight);
    out.ascent = static_cast<std::uint16_t>(tm.tmAscent);

    for (int c = kFirst; c <= kLast; ++c) {
        const wchar_t wc = static_cast<wchar_t>(c);
        SIZE size = {};
        GetTextExtentPoint32W(f->dc, &wc, 1, &size);
        const int advance = size.cx < f->cellW ? size.cx : f->cellW;
        out.advance[c] = static_cast<std::uint8_t>(advance);

        std::memset(f->bits, 0, static_cast<std::size_t>(f->cellW) * f->cellH * 4);
        TextOutW(f->dc, 0, 0, &wc, 1);
        GdiFlush();
        // Italic glyphs overhang their advance; keep the cell width they may touch (midp.cpp).
        const int cw = (advance + out.height / 2 + 1) < f->cellW ? (advance + out.height / 2 + 1) : f->cellW;
        Glyph g;
        g.ch = static_cast<std::uint16_t>(c);
        g.cw = static_cast<std::uint16_t>(cw);
        const int stride = (cw + 7) / 8;
        g.bits.assign(static_cast<std::size_t>(stride) * out.height, 0);
        const std::uint32_t* pixels = static_cast<const std::uint32_t*>(f->bits);
        for (int y = 0; y < out.height && y < f->cellH; ++y)
            for (int x = 0; x < cw; ++x)
                if ((pixels[y * f->cellW + x] & 0xff) > 127)
                    g.bits[static_cast<std::size_t>(y) * stride + (x >> 3)] |= static_cast<std::uint8_t>(0x80u >> (x & 7));
        out.glyphs.push_back(std::move(g));
    }
    return out;
}

void put16(std::vector<std::uint8_t>& v, std::uint16_t x) {
    v.push_back(static_cast<std::uint8_t>(x & 0xff));
    v.push_back(static_cast<std::uint8_t>(x >> 8));
}

} // namespace

int main(int argc, char** argv) {
    const char* outPath = argc > 1 ? argv[1] : "font_atlas_data.cpp";
    std::vector<std::uint8_t> blob;
    blob.push_back('P');
    blob.push_back('F');
    blob.push_back('A');
    blob.push_back('1');

    std::vector<FaceData> faces;
    for (int style = 0; style < 4; ++style)
        for (int size = 0; size < 3; ++size) faces.push_back(rasterize(kPx[size], style));

    put16(blob, static_cast<std::uint16_t>(faces.size()));
    for (const FaceData& f : faces) {
        put16(blob, f.px);
        blob.push_back(f.style);
        blob.push_back(0);
        put16(blob, f.height);
        put16(blob, f.ascent);
        blob.insert(blob.end(), f.advance, f.advance + 256);
        put16(blob, static_cast<std::uint16_t>(f.glyphs.size()));
        for (const Glyph& g : f.glyphs) {
            put16(blob, g.ch);
            put16(blob, g.cw);
            blob.insert(blob.end(), g.bits.begin(), g.bits.end());
        }
    }

    FILE* out = std::fopen(outPath, "wb");
    if (!out) {
        std::fprintf(stderr, "cannot write %s\n", outPath);
        return 1;
    }
    std::fprintf(out,
                 "// Generated by sot/port/vita/fontgen/make_font_atlas (GDI, Tahoma 12/14/16 px, styles 0-3).\n"
                 "// Do not edit by hand; rerun the generator after changing the sizes or the face.\n"
                 "#include \"font_atlas_data.h\"\n\nnamespace popatlas {\n\nconst unsigned char kFontAtlas[] = {\n");
    for (std::size_t i = 0; i < blob.size(); ++i) {
        std::fprintf(out, "0x%02x,", blob[i]);
        std::fputc((i % 20 == 19) ? '\n' : ' ', out);
    }
    std::fprintf(out, "\n};\n\nconst unsigned int kFontAtlasSize = %zu;\n\n} // namespace popatlas\n", blob.size());
    std::fclose(out);
    std::printf("wrote %s: %zu bytes, %zu faces\n", outPath, blob.size(), faces.size());
    return 0;
}
