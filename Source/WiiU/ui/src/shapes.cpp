// Implementation of the procedural shape helpers.
#include "rmg_ui/shapes.hpp"

#include <cmath>

namespace rmg_ui {

void fillRect(GlRenderer &gl, const Rect &r, const Color &c) {
    if (r.w <= 0.0f || r.h <= 0.0f) return;
    gl.drawSolid(r, c);
}

void strokeRect(GlRenderer &gl, const Rect &r, float thickness, const Color &c) {
    if (r.w <= 0.0f || r.h <= 0.0f || thickness <= 0.0f) return;
    const float t = thickness;
    fillRect(gl, {r.x, r.y, r.w, t}, c);
    fillRect(gl, {r.x, r.y + r.h - t, r.w, t}, c);
    fillRect(gl, {r.x, r.y + t, t, r.h - 2.0f * t}, c);
    fillRect(gl, {r.x + r.w - t, r.y + t, t, r.h - 2.0f * t}, c);
}

void fillChamferRect(GlRenderer &gl, const Rect &r, float chamfer, const Color &c) {
    const float k = chamfer;
    if (r.w <= 2.0f * k || r.h <= 2.0f * k) {
        fillRect(gl, r, c);
        return;
    }
    fillRect(gl, {r.x + k, r.y, r.w - 2.0f * k, r.h}, c);
    fillRect(gl, {r.x, r.y + k, k, r.h - 2.0f * k}, c);
    fillRect(gl, {r.x + r.w - k, r.y + k, k, r.h - 2.0f * k}, c);
    // Corner triangles, one per corner.
    gl.drawTriangle(r.x + k, r.y, r.x, r.y + k, r.x + k, r.y + k, c);
    gl.drawTriangle(r.x + r.w - k, r.y, r.x + r.w, r.y + k, r.x + r.w - k, r.y + k, c);
    gl.drawTriangle(r.x, r.y + r.h - k, r.x + k, r.y + r.h, r.x + k, r.y + r.h - k, c);
    gl.drawTriangle(r.x + r.w, r.y + r.h - k, r.x + r.w - k, r.y + r.h, r.x + r.w - k, r.y + r.h - k, c);
}

void fillCircle(GlRenderer &gl, float cx, float cy, float radius, const Color &c, int segments) {
    if (radius <= 0.0f || segments < 3) return;
    const float step = 6.2831853f / static_cast<float>(segments);
    for (int i = 0; i < segments; ++i) {
        const float a0 = step * static_cast<float>(i);
        const float a1 = step * static_cast<float>(i + 1);
        gl.drawTriangle(cx, cy, cx + radius * std::cos(a0), cy + radius * std::sin(a0),
                        cx + radius * std::cos(a1), cy + radius * std::sin(a1), c);
    }
}

void fillChevronDown(GlRenderer &gl, float cx, float cy, float size, const Color &c) {
    const float h = size * 0.5f;
    gl.drawTriangle(cx - h, cy - h * 0.5f, cx + h, cy - h * 0.5f, cx, cy + h * 0.5f, c);
}

void fillTriangleRight(GlRenderer &gl, float x, float y, float size, const Color &c) {
    gl.drawTriangle(x, y, x, y + size, x + size * 0.866f, y + size * 0.5f, c);
}

}  // namespace rmg_ui
