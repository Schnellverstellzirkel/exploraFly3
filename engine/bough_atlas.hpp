#pragma once
#include "branches.hpp"
#include "gpu.hpp"

namespace fly {
// Immutable foliage data baked from the same L0 vertices and leaf masks
// used nearby. Stored as a 12-layer (3 species x 4 variants) 2D texture array
// of 8x8 biased hemispherical octahedral views. Bind both outputs using gpu.linear.
struct BoughAtlas {
    Image surface, detail;
    static constexpr int grid = 8;
    static constexpr int views = grid * grid;
    static constexpr uint32_t layers = branches::speciesCount * branches::variants;
    static constexpr VkExtent2D tile{64, 80};
    static constexpr VkExtent2D shape{tile.width * grid, tile.height * grid};
    static constexpr int levels = 4;
    void create(const Gpu &gpu, const branches::Library &library, const Buffer &geometry,
                const Image &strips);
};
} // namespace fly
