#pragma once
#include "stand.hpp"

namespace fly {
// A receiver footprint at z=0. The light pass shears taller casters onto
// this plane, so resolution on the ground is independent of sun elevation.
struct SunField {
    V3 sun{};
    F4 plane{};
    Image surface;

    void allocate(const Gpu &gpu, V3 light, V3 centre, double span, uint32_t samples);
    void capture(const Gpu &gpu, const HeightMesh &ground, const Buffer &points,
                 const Buffer &faces, const Buffer &buildings, uint32_t count, const Stand &forest);
};
} // namespace fly
