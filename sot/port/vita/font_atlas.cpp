// Parses the embedded atlas (font_atlas_data.cpp) into faces and glyph masks.
//
// Layout: "PFA1", u16 face count, then per face u16 px, u8 style, u8 pad, u16 height, u16 ascent,
// 256 u8 advances, u16 glyph count, then per glyph u16 char, u16 cw, (cw + 7) / 8 * height bits.
#include "font_atlas.h"

#include <cstring>
#include <vector>

#include "font_atlas_data.h"

namespace popatlas {
namespace {

struct GlyphRec {
    char16_t ch = 0;
    std::uint16_t cw = 0, stride = 0;
    const unsigned char* bits = nullptr;
};

struct FaceRec {
    Face pub;
    std::vector<GlyphRec> glyphs;
};

std::vector<FaceRec> g_faces;
bool g_parsed = false;

std::uint16_t read16(const unsigned char*& p, const unsigned char* end) {
    if (p + 2 > end) {
        p = end;
        return 0;
    }
    const std::uint16_t v = static_cast<std::uint16_t>(p[0] | (p[1] << 8));
    p += 2;
    return v;
}

void parse() {
    g_parsed = true;
    const unsigned char* p = kFontAtlas;
    const unsigned char* end = kFontAtlas + kFontAtlasSize;
    if (end - p < 6 || std::memcmp(p, "PFA1", 4) != 0) return;
    p += 4;
    const int count = read16(p, end);
    for (int i = 0; i < count && p + 4 + 256 <= end; ++i) {
        FaceRec fr;
        fr.pub.px = read16(p, end);
        if (p + 2 > end) break;
        fr.pub.style = *p++;
        ++p; // pad
        fr.pub.height = read16(p, end);
        fr.pub.ascent = read16(p, end);
        if (p + 256 > end) break;
        fr.pub.advance = p;
        p += 256;
        const int glyphs = read16(p, end);
        for (int g = 0; g < glyphs; ++g) {
            GlyphRec rec;
            rec.ch = static_cast<char16_t>(read16(p, end));
            rec.cw = read16(p, end);
            rec.stride = static_cast<std::uint16_t>((rec.cw + 7) / 8);
            const std::size_t bytes = static_cast<std::size_t>(rec.stride) * static_cast<std::size_t>(fr.pub.height);
            if (p + bytes > end) {
                p = end;
                break;
            }
            rec.bits = p;
            p += bytes;
            fr.glyphs.push_back(rec);
        }
        g_faces.push_back(std::move(fr));
    }
}

} // namespace

const Face* face(int px, int style) {
    if (!g_parsed) parse();
    for (const FaceRec& f : g_faces)
        if (f.pub.px == px && f.pub.style == style) return &f.pub;
    return nullptr;
}

bool glyph(const Face& f, char16_t c, int& width, const unsigned char*& bits, int& strideBytes) {
    if (!g_parsed) parse();
    for (const FaceRec& f2 : g_faces) {
        if (&f2.pub != &f) continue;
        for (const GlyphRec& g : f2.glyphs) {
            if (g.ch != c) continue;
            width = g.cw;
            bits = g.bits;
            strideBytes = g.stride;
            return true;
        }
        return false;
    }
    return false;
}

} // namespace popatlas
