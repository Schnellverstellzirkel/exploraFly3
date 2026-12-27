#pragma once
#include "pass.hpp"
#include "terrain.hpp"

namespace fly::erosion {
struct Cache {
    static constexpr uint32_t side = 256;
    Image atlas, ground;
    Pass capture;
    F4 previous{};

    void create(const Gpu &gpu, const Image &heights, const Image &lakes, const Image &climate,
                const Buffer &grades);
    bool update(VkCommandBuffer cmd, const GridFrame &grid, float clearance2 = 0.f);
};
} // namespace fly::erosion
