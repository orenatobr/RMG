// Text drawing with the baked font atlas (see assets/tools/bake_font.py).
#ifndef RMG_UI_TEXT_HPP
#define RMG_UI_TEXT_HPP

#include <string>
#include <string_view>

#include "rmg_ui/font_data.hpp"
#include "rmg_ui/gl_renderer.hpp"

namespace rmg_ui {

enum class TextAlign {
    kLeft,
    kCenter,
    kRight,
};

class TextRenderer {
  public:
    explicit TextRenderer(GlRenderer &gl) : gl_(gl) {}

    // Advance width of text in canvas units.
    float width(FontFaceId face, std::string_view text) const;
    // Height of one line of the face, in canvas units.
    float lineHeight(FontFaceId face) const;

    // Draws text so that y is the top of the line box. x is the left, center or right edge per align.
    void draw(FontFaceId face, float x, float y, std::string_view text, const Color &c,
              TextAlign align = TextAlign::kLeft) const;

    // Returns text, shortened with "..." if needed, so that its width is at most maxWidth.
    std::string fit(FontFaceId face, std::string_view text, float maxWidth) const;

  private:
    GlRenderer &gl_;
};

}  // namespace rmg_ui

#endif  // RMG_UI_TEXT_HPP
