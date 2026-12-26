#pragma once
#include "pass.hpp"
#include "patches.hpp"

namespace fly {
struct Relief {
    Tiles tiles;
    Image heights;
    Buffer indices, instances;
    Pass pipeline;
    void create(const Gpu &gpu, const Terrain &field);
    int draw(VkCommandBuffer cmd, uint32_t frame, const Terrain &field, Image &depth,
             const Camera &camera, double density, bool reflection = false, double level = 0);
};
} // namespace fly
