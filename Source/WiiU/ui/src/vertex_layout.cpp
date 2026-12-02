// Host-checkable part of the vertex layout. See vertex_layout.hpp.
#include "rmg_ui/vertex_layout.hpp"

namespace rmg_ui {

bool isGx2glSupportedAttrib(const VertexAttribLayout &attrib) {
    if (attrib.components < 1 || attrib.components > 4) return false;
    switch (attrib.type) {
    case VertexComponentType::kFloat:
        return true;
    case VertexComponentType::kUnsignedByte:
    case VertexComponentType::kUnsignedShort:
        return attrib.components != 3;
    }
    return false;
}

}  // namespace rmg_ui
