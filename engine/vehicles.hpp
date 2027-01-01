#pragma once
#include "pass.hpp"
#include "traffic.hpp"

namespace fly {
struct SunField;

struct Vehicles {
    Traffic traffic;
    Buffer bodies, instances;
    Pass opaque, shadows;
    std::array<uint32_t, Vehicle::types + 1> first{};
    uint32_t count{};
    void create(const Gpu &gpu, Binding scene, VkFormat color, const Image &depth,
                const SunField &sun);
    void draw(VkCommandBuffer cmd, uint32_t frame, Point eye, const Lens &lens, double seconds,
              const HeightMesh &ground, std::span<const RoadSpan> decks);
    void shade(VkCommandBuffer cmd, uint32_t frame, Image &hdr) const;
};
} // namespace fly
