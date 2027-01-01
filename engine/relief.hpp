#pragma once
#include "pass.hpp"
#include "patches.hpp"
#include "ridge_light.hpp"

namespace fly {
struct Relief {
    Tiles tiles;
    Image heights;
    Buffer indices, instances, grades;
    Pass pipeline;
    Outcrops outcrop;
    RidgeLight ridge;
    bool hasWater{};
    bool horizon{true};
    void create(const Gpu &gpu, const Terrain &field, const Image *lakeMask = nullptr,
                const Survey *cover = nullptr, const ContactLakes *lakes = nullptr);
    int draw(VkCommandBuffer cmd, uint32_t frame, const Terrain &field, Image &depth,
             const Camera &camera, double density, bool reflection = false, double level = 0,
             MeshLimits *selected = nullptr, VkExtent2D rear = {}, bool clearDepth = true);
};
} // namespace fly
