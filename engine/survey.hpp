#pragma once
#include "terrain.hpp"
#include "gpu.hpp"

namespace fly {
// Fractions of vegetation index, exposed snow and forest cover, plus a
// terrain-normalized reflectance scale. Each texel covers one 10m square.
struct Survey {
    std::array<std::vector<uint16_t>, 2> cells;
    void read(const Terrain &field);
    void upload(const Gpu &gpu, Image &image) const;

  private:
    std::string source;
};
} // namespace fly
