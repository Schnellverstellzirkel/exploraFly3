#pragma once
#include "pass.hpp"
#include "terrain.hpp"

namespace fly {
// A sheared light-space atlas. First vector maps world samples to ray columns,
// second contains the height lost in one step by the sun's upper/lower limbs.
struct Sweep {
    F4 axis; // y-major flag, major step, minor step, major start
    F4 slopes;
    static Sweep forSun(VkExtent2D size, V3 sun);
    int lineCount(VkExtent2D size) const;
};

struct Shadow {
    Image field;
    Pass pass;
    Sweep sweep{};
    bool initialized{};
    void create(const Gpu &gpu, const Image &heights);
    bool update(VkCommandBuffer cmd, V3 sun);
};
} // namespace fly
