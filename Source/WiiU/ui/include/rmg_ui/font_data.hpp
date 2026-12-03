// Metrics and atlas layout for the baked UI font (generated data lives in ui/generated/font_data.cpp).
#ifndef RMG_UI_FONT_DATA_HPP
#define RMG_UI_FONT_DATA_HPP

#include <cstdint>

namespace rmg_ui {

inline constexpr int kFontAtlasWidth = 512;
inline constexpr int kFontAtlasHeight = 512;

// One rasterized glyph. Bearings are relative to the pen position on the baseline (y grows down).
struct FontGlyph {
    uint32_t codepoint;
    uint16_t x;
    uint16_t y;
    uint16_t w;
    uint16_t h;
    int16_t bearingX;
    int16_t bearingY;
    uint16_t advance;
};

// A baked face: a contiguous glyph range for ASCII 32 to 126.
struct FontFace {
    uint16_t firstGlyph;
    uint16_t glyphCount;
    uint16_t pixelSize;
    uint16_t ascent;
    uint16_t lineHeight;
};

// Indices into kFontFaces, in the order the bake script emits them.
enum FontFaceId : uint8_t {
    kFaceTitle = 0,  // Press Start 2P 32px, headings only.
    kFaceLabel = 1,  // Rubik SemiBold 30px, labels and panel headers.
    kFaceBody = 2,   // Rubik Medium 24px, body and list text.
    kFaceCount = 3,
};

extern const uint8_t kFontAtlasAlpha[kFontAtlasWidth * kFontAtlasHeight];
extern const FontGlyph kFontGlyphs[];
extern const FontFace kFontFaces[];

}  // namespace rmg_ui

#endif  // RMG_UI_FONT_DATA_HPP
