#pragma once
#include "branches.hpp"
#include "gpu.hpp"

namespace fly {
// Immutable foliage data baked from the same L0 vertices and leaf masks
// used nearby. Bind both outputs using gpu.linear.
struct BoughAtlas {
    Image surface, detail;
    static constexpr int views = 32;
    static constexpr VkExtent2D shape{1024, 1920};
    static constexpr int levels = 4;
    void create(const Gpu &gpu, const branches::Library &library, const Buffer &geometry,
                const Image &strips);
};
} // namespace fly
