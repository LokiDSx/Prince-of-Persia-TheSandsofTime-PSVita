// Embedded font atlas: the fonts the game draws, rasterized on the PC by fontgen and linked into
// builds that have no GDI (the PS Vita port).
#pragma once
#include <cstdint>

namespace popatlas {

struct Face {
    int px = 0;                    // pixel size it was rasterized at (12, 14, 16)
    int style = 0;                 // Font::STYLE_* bits (0-3)
    int height = 0, ascent = 0;    // as GetTextMetricsW reported them
    const unsigned char* advance = nullptr; // 256 entries: advance width per character
};

// The face rasterized at `px`/`style`, or null when the atlas has no such face.
const Face* face(int px, int style);

// Coverage mask of `c` (U+0020..U+00FF): `cw` x face.height bits, each row padded to whole bytes.
bool glyph(const Face& f, char16_t c, int& width, const unsigned char*& bits, int& strideBytes);

} // namespace popatlas
