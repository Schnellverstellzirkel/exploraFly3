#pragma once
#include "solar_pages.hpp"

namespace fly {
// A receiver footprint at z=0. The light pass shears taller casters onto
// this plane, so resolution on the ground is independent of sun elevation.
struct SunField {
    V3 sun{};
    F4 plane{};
    Image surface, tiles, directory;
    SolarPages::Layout layout{};
    uint32_t used{}, triangles{}, crowns{};

    void allocate(const Gpu &gpu, V3 light, V3 centre, double span, uint32_t samples);
    void capture(const Gpu &gpu, const HeightMesh &ground, const Buffer &points,
                 const Buffer &faces, const Buffer &buildings,
                 std::span<const SiteVertex> structures, const Stand &forest,
                 std::span<const Stand::Tree> canopy);
};
} // namespace fly
