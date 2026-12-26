#pragma once
#include "pass.hpp"
#include "wyvern.hpp"

namespace fly::wyvern {
// A narrow orthographic map in the light's direction. Each sample stores
// the opacity and opacity-weighted depth of the first canopy crossing.
struct PaneShadow {
    Image transfer, depth;
    Pass caster;
    uint32_t first{}, count{};

    void create(const Gpu &gpu, Binding scene, Binding vertices, const Model &mesh,
                uint32_t side = 96);
    // Reuse the index buffer already bound by the opaque shadow draw.
    void record(VkCommandBuffer cmd, uint32_t frame, const void *parameters);
};
} // namespace fly::wyvern
