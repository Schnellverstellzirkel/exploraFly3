#pragma once
#include "site.hpp"
#include "stand.hpp"

namespace fly {
// Pages in the plane normal to the sun. The receiver set determines
// residency. The caster set can extend arbitrarily far towards the light.
struct SolarPages {
    static constexpr int pixels = 64, apron = 2, stride = pixels + 2 * apron, columns = 60;

    struct Ref {
        uint32_t first, page;
    };

    static constexpr int rowsPerPass = 4, passes = columns / rowsPerPass;
    using Starts = std::array<uint32_t, passes + 1>;
    Starts solidStart{}, treeStart{};

    struct Layout {
        F4 u, v, tile;
    } layout{};

    uint32_t width{}, height{}, allocated{};
    std::vector<uint16_t> map;
    std::vector<Ref> triangles, trees;

    void build(V3 sun, const HeightMesh &ground, std::span<const SiteVertex> structures, F4 origin,
               std::span<const Stand::Tree> canopy);
};
} // namespace fly
