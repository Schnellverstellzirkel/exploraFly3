#pragma once
#include "pass.hpp"
#include "spectrum.hpp"

namespace fly::water {
struct Waves {
    Image seed;
    Buffer rows, surface;
    Pass first, last;
    void create(const Gpu &gpu, const Spectrum &spectrum, bool inspect = false);
    void transform(VkCommandBuffer cmd, double seconds, bool inspect = false);
};
} // namespace fly::water

namespace fly::water {
struct Filters {
    static constexpr int levels = 5;
    Image map;
    Mip targets[levels];
    Pass reduce;

    void create(const Gpu &gpu, const Buffer &values);
    void update(VkCommandBuffer cmd);
};
} // namespace fly::water
