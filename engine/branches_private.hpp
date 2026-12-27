#pragma once
#include "branches.hpp"
#include "space.hpp"
#include <array>

namespace fly::branches::detail {
struct Random {
    uint32_t state;

    double operator()() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return double(state >> 8) * (1. / 16777216.);
    }

    double signedUnit() { return 2 * (*this)() - 1; }
};

// Each species occupies a row in a 4x4 atlas. Two terminal sprays, a
// secondary branch assembled from sprays, then the whole bough. Bark is
// the last row. The half-texel guard at the 8x8 mip occupies 16 texels
// at maximum resolution.
constexpr int tileSize = Library::width / 4;
constexpr int edge = tileSize / 16;
constexpr int extent = tileSize - 2 * edge;

constexpr int spray(Species s, int which = 0) {
    return 4 * s + which;
}

constexpr int bark(Species s) {
    return 12 + s;
}

// Attachment along parent, tip displacement to the side and along parent,
// full width (all in parent coordinates), image variant. The same layout
// is used for 3D assembly and for projecting it into the next coarser LOD.
struct Offshoot {
    double start, x, y, width;
    int tile;
};

inline std::array<Offshoot, 11> sprigs(Species s) {
    Random rnd{0x9aa31u + uint32_t(s)};
    std::array<Offshoot, 11> out;
    for (int i = 0; i < 10; ++i) {
        double f = i * .1;
        double y = .055 + .65 * f + .029 * rnd.signedUnit();
        double tip = std::min(.89, y + .37 - .12 * f + .075 * rnd.signedUnit());
        double width = .30 - .069 * f + .036 * rnd.signedUnit();
        double x = .35 - .19 * f * f + .036 * rnd.signedUnit();
        out[i] = {y, i % 2 ? x : -x, tip, width, spray(s, rnd() < .5)};
    }
    out.back() = {.57, .025 * rnd.signedUnit(), 1., .32, spray(s)};
    return out;
}

inline std::array<Offshoot, 3> fans(Species s) {
    double base = s == spruce ? .055 : s == pine ? .345 : .235;
    return {{{base, -.257, .706, .491, spray(s, 2)},
             {base + .082, .255, .792, .493, spray(s, 2)},
             {base + .276, .018, 1., .52, spray(s, 2)}}};
}

// Average opacity within the active square and a conservative envelope
// of the alpha-test silhouette. Widths are half-extents in UV space.
struct Mask {
    double coverage = 0., half = 0., root = .033, tip = .033;
    double probeWidth = 0., probeLength = 0.;
};

using Cover = std::array<Mask, 16>;
Cover makeAtlas(Library &lib, Habitat habitat = Habitat::boreal);
} // namespace fly::branches::detail
