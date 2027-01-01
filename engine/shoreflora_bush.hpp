#pragma once
#include "branches.hpp"
#include "space.hpp"
#include <array>

namespace fly::shore {
inline constexpr int bushes = 16, forms = bushes + 8, stems = 6, shoots = 5;
inline constexpr int bushVertices = stems * (9 + 6 * shoots);
inline constexpr int bushIndices = stems * (36 + 12 * shoots);

static_assert(bushVertices == 234 && bushes == 16);
// Full-size plants use 26 x 26 tiles, companions use 13 x 13.
inline constexpr uint32_t maskSide = 40, maskColumns = 26, maskRows = 33;
inline constexpr double maskSpan = 1.64;

struct Shrubs {
    std::array<F4, forms * stems> centres;
    std::array<branches::Vertex, forms * bushVertices> vertices;
    std::array<uint16_t, bushIndices> indices;
};

Shrubs coppice();
} // namespace fly::shore
