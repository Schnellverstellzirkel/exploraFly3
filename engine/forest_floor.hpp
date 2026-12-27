#pragma once
#include "forest_pages.hpp"

namespace fly {
// Stand effects in a world-aligned 80 m square around the observer. The
// width is an integral number of the 8 m steps, including the filter apron.
struct ForestFloor {
    static constexpr int extent = 1280, halfMetres = 40;
    static constexpr VkDeviceSize stride = sizeof(F4) * 4 * crownCapacity;
    Image influence, grain;
    Buffer sites;
    Pass project;
    int x{}, y{};
    unsigned size{};
    unsigned resident{};

    Binding fieldBinding(const Gpu &gpu, const Image &standIn) const {
        return slot(32, texture(influence.view ? influence : standIn, gpu.linear));
    }

    Binding grainBinding(const Gpu &gpu, const Image &standIn) const {
        return slot(33, texture(grain.view ? grain : standIn, gpu.repeat));
    }

    void create(const Gpu &gpu);
    F4 update(VkCommandBuffer cmd, uint32_t frame, const ForestPages &pages, Point eye);
};
} // namespace fly
