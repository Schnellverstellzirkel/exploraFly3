#pragma once
#include "space.hpp"
#include <array>
#include <cstdint>

namespace fly::shore {
inline constexpr int shapes = 128;
inline constexpr int shapeVertices = 24;
inline constexpr int shapeIndices = 132;
inline constexpr int shapePlanes = 14;

// Six fractured faces and eight triangular spalls. Every variant uses the
// same index stream so a whole field needs a single indexed instance draw.
struct ShapeVertex {
    uint32_t xy, zWidth, normal, param;
};

struct Library {
    std::array<ShapeVertex, shapes * shapeVertices> vertices;
    std::array<F4, shapes * shapePlanes> planes;
    std::array<F4, shapes * 2> bounds;
    std::array<uint16_t, shapeIndices> indices;
};

Library fractures();
} // namespace fly::shore
