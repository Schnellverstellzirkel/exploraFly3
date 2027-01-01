#pragma once
#include "terrain.hpp"
#include "gpu.hpp"
#include "crowns.hpp"

namespace fly {
// Fractions of vegetation index, exposed snow and forest cover, plus a
// terrain-normalized reflectance scale. Each texel covers one 10m square.
struct Survey {
    std::array<std::vector<uint16_t>, 2> cells;
    std::vector<uint32_t> clearance; // Immutable while streaming the current atlas.
    // Keys order region then 128 m page. Positions have the same centred
    // 1/16 m quantisation as measured crowns, relative to the page origin.
    struct Plant {
        uint32_t key;
        Crown tree;
    };
    static constexpr uint32_t pages = 320 * 320;
    std::vector<Plant> planted;
    std::vector<Crown> observed; // Reused for root clearance before streaming.

    void read(const Terrain &field);
    void upload(const Gpu &gpu, Image &image) const;

  private:
    std::string source;
};
} // namespace fly
