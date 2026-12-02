// Plain geometry and color types shared by the renderer and the GL-free widget logic.
#ifndef RMG_UI_GEOMETRY_HPP
#define RMG_UI_GEOMETRY_HPP

namespace rmg_ui {

// Axis-aligned rectangle on the UI canvas, origin at the top-left corner.
struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    bool contains(float px, float py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

// Straight (non-premultiplied) RGBA color, each channel in [0, 1].
struct Color {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

// Texture coordinates of a sub-rectangle of the atlas, in [0, 1].
struct UvRect {
    float u0 = 0.0f;
    float v0 = 0.0f;
    float u1 = 0.0f;
    float v1 = 0.0f;
};

// Returns c with its alpha multiplied by factor.
inline Color withAlpha(Color c, float factor) {
    c.a *= factor;
    return c;
}

}  // namespace rmg_ui

#endif  // RMG_UI_GEOMETRY_HPP
