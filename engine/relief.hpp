#pragma once
#include "pass.hpp"
#include "patches.hpp"

namespace fly {
struct Relief {
    Tiles tiles;
    Image heights;
    Buffer indices, instances, grades;
    Pass pipeline;
    bool hasWater{};
    void create(const Gpu &gpu, const Terrain &field, const Image *lakeMask = nullptr);
    int draw(VkCommandBuffer cmd, uint32_t frame, const Terrain &field, Image &depth,
             const Camera &camera, double density, bool reflection = false, double level = 0,
             MeshLimits *selected = nullptr, VkExtent2D rear = {}, bool clearDepth = true);
};
} // namespace fly
