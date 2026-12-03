// Vertex attribute layout of the UI renderer, kept free of GL headers so host tests can check it.
#ifndef RMG_UI_VERTEX_LAYOUT_HPP
#define RMG_UI_VERTEX_LAYOUT_HPP

#include <cstddef>

namespace rmg_ui {

/** Component types the renderer can use, named after their GL counterparts. */
enum class VertexComponentType {
    kFloat,
    kUnsignedByte,
    kUnsignedShort,
};

/** One vertex attribute: shader location, component count, component type and byte offset in the vertex. */
struct VertexAttribLayout {
    unsigned location;
    int components;
    VertexComponentType type;
    bool normalized;
    std::size_t offset;
};

/** Byte size of one vertex in the renderer's VBO (position, uv and color, all 32-bit floats). */
inline constexpr std::size_t kUiVertexStride = 8 * sizeof(float);

/** The three attributes of the UI shader: aPos (vec2), aUv (vec2) and aColor (vec4). */
inline constexpr VertexAttribLayout kUiVertexLayout[] = {
    {0, 2, VertexComponentType::kFloat, false, 0},
    {1, 2, VertexComponentType::kFloat, false, 2 * sizeof(float)},
    {2, 4, VertexComponentType::kFloat, false, 4 * sizeof(float)},
};

/**
 * Returns true when gx2gl can translate the attribute into a GX2 fetch shader entry. The accepted set mirrors
 * gx2gl's map_vertex_attrib_format: float with 1 to 4 components, and unsigned byte or unsigned short with 1,
 * 2 or 4 components (3 is rejected for these byte and short types).
 */
bool isGx2glSupportedAttrib(const VertexAttribLayout &attrib);

}  // namespace rmg_ui

#endif  // RMG_UI_VERTEX_LAYOUT_HPP
