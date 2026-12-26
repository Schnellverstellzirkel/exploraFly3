#pragma once
#include "pass.hpp"
#include "spectrum.hpp"

namespace fly::water {

// Immutable fields derived from each terrain atlas during its upload.
struct Basins {
    static constexpr uint32_t step = 4;
    Image coast, optics;

    void create(const Gpu &gpu, const Image &heights, const Image &lakes, Breeze wind = {});
};
} // namespace fly::water
