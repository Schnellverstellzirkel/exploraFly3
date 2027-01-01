#pragma once
#include "pass.hpp"
#include "terrain.hpp"

namespace fly {
// Store quarter-cell elevations and their survey support at fixed world
// coordinates. The incoming strips are decoded once, shared by every pixel.
struct StrataCache {
    Image field;
    Pass decode;
    int x{}, y{};
    void create(const Gpu &, const Image &heights, const Buffer &grades, bool active);
    bool update(VkCommandBuffer, const GridFrame &);
};
} // namespace fly
