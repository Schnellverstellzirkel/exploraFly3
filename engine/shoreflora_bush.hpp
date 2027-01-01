#pragma once
#include "branches.hpp"
#include "space.hpp"
#include <array>

namespace fly::shore {
inline constexpr int bushes = 16, forms = bushes + 8, stems = 6, shoots = 5;
inline constexpr int bushVertices = stems * (9 + 6 * shoots);
inline constexpr int bushIndices = stems * (36 + 12 * shoots);

// The only resolved mesh is shared by every projection. Each shoot has
// 21 terminal branches, one axial stem and 201 rounded blades.
inline constexpr int blades = 10 * (12 + 7) + 11, wood = 2 * 10 + 2;
inline constexpr int shootVertices = 4 * blades + 6 * wood;
inline constexpr int shootIndices = 6 * blades + 18 * wood;
static_assert(shootVertices == 936 && shootIndices == 1602);
static_assert(bushVertices == 234 && bushes == 16);
// Full-size plants use 26 x 26 tiles, companions use 13 x 13.
inline constexpr uint32_t maskSide = 40, maskColumns = 26, maskRows = 33;
inline constexpr double maskSpan = 1.64;

struct Shrubs {
    std::array<F4, forms * stems> centres;
    std::array<branches::Vertex, forms * bushVertices> vertices;
    std::array<branches::Vertex, shootVertices> shoot;
    std::array<uint16_t, bushIndices> indices;
    std::array<uint16_t, shootIndices> terminals;
};

Shrubs coppice();
} // namespace fly::shore
