#pragma once
#include "space.hpp"
#include <cstdint>

namespace fly {
struct RidgeFrame {
    F4 right, up;
    F4 centre[2], offset[2];
    // Relative sun-axis centres for 4 x 4 virtual pages per scale.
    // One byte per page, with zero reserved for an empty or pending page.
    uint32_t slabs[2][4];
};
} // namespace fly
