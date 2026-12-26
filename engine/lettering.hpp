#pragma once
#include <cstdint>
#include <vector>

namespace fly::wyvern {
// ASCII 32–95, eight by eight tiles. Channel R contains metric distance
// from stroke centres. GBA hold area coverage at three stroke weights.
// Twelve unused punctuation tiles store naval paint stencils. There
// R is signed outline distance and GBA hold equal area samples.
struct Lettering {
    static constexpr int tile = 64, width = tile * 8, levels = 4;

    struct Ink {
        uint8_t distance, light, normal, heavy;
    };

    std::vector<Ink> atlas;
    Lettering();
};
} // namespace fly::wyvern
