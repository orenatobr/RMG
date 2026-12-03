// Procedural shapes built from the renderer's quads and triangles. No image assets are needed.
#ifndef RMG_UI_SHAPES_HPP
#define RMG_UI_SHAPES_HPP

#include "rmg_ui/gl_renderer.hpp"

namespace rmg_ui {

// Filled rectangle.
void fillRect(GlRenderer &gl, const Rect &r, const Color &c);

// Rectangle outline with the given thickness drawn inside r.
void strokeRect(GlRenderer &gl, const Rect &r, float thickness, const Color &c);

// Rectangle with its four corners cut at 45 degrees (the faceted panel shape).
void fillChamferRect(GlRenderer &gl, const Rect &r, float chamfer, const Color &c);

// Filled circle approximated with a triangle fan.
void fillCircle(GlRenderer &gl, float cx, float cy, float radius, const Color &c, int segments = 24);

// Downward-pointing chevron (used for submenu arrows). Points toward +y.
void fillChevronDown(GlRenderer &gl, float cx, float cy, float size, const Color &c);

// Right-pointing triangle (play or open indicator).
void fillTriangleRight(GlRenderer &gl, float x, float y, float size, const Color &c);

}  // namespace rmg_ui

#endif  // RMG_UI_SHAPES_HPP
