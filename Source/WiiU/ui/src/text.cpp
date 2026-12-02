// Implementation of the baked-atlas text renderer.
#include "rmg_ui/text.hpp"

namespace rmg_ui {
namespace {

constexpr int kFirstGlyph = 32;
constexpr int kLastGlyph = 126;

// Maps a byte to a printable ASCII codepoint the atlas contains. Anything else becomes '?'.
unsigned char printable(unsigned char c) {
    return (c >= kFirstGlyph && c <= kLastGlyph) ? c : '?';
}

const FontGlyph &glyphFor(const FontFace &face, unsigned char c) {
    return kFontGlyphs[face.firstGlyph + (printable(c) - kFirstGlyph)];
}

}  // namespace

float TextRenderer::width(FontFaceId face, std::string_view text) const {
    const FontFace &f = kFontFaces[face];
    float w = 0.0f;
    for (unsigned char c : text) w += static_cast<float>(glyphFor(f, c).advance);
    return w;
}

float TextRenderer::lineHeight(FontFaceId face) const { return static_cast<float>(kFontFaces[face].lineHeight); }

void TextRenderer::draw(FontFaceId face, float x, float y, std::string_view text, const Color &c,
                        TextAlign align) const {
    const FontFace &f = kFontFaces[face];
    float pen = x;
    const float total = width(face, text);
    if (align == TextAlign::kCenter) pen = x - total * 0.5f;
    if (align == TextAlign::kRight) pen = x - total;
    const float baseline = y + static_cast<float>(f.ascent);
    const float atlasW = static_cast<float>(kFontAtlasWidth);
    const float atlasH = static_cast<float>(kFontAtlasHeight);
    for (unsigned char ch : text) {
        const FontGlyph &g = glyphFor(f, ch);
        if (g.w > 0 && g.h > 0) {
            const Rect dst{pen + g.bearingX, baseline + g.bearingY, static_cast<float>(g.w), static_cast<float>(g.h)};
            const UvRect uv{g.x / atlasW, g.y / atlasH, (g.x + g.w) / atlasW, (g.y + g.h) / atlasH};
            gl_.drawTexture(dst, uv, c);
        }
        pen += static_cast<float>(g.advance);
    }
}

std::string TextRenderer::fit(FontFaceId face, std::string_view text, float maxWidth) const {
    if (width(face, text) <= maxWidth) return std::string(text);
    const std::string ellipsis = "...";
    std::string out(text);
    while (!out.empty() && width(face, out) + width(face, ellipsis) > maxWidth) out.pop_back();
    return out + ellipsis;
}

}  // namespace rmg_ui
