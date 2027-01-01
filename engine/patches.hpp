#pragma once
#include "camera.hpp"
#include "terrain.hpp"
#include <span>

namespace fly {
// One 16x16 patch. Levels use vertex spacings 2.5 m, 5 m, 10 m, ...
constexpr int patchCells = 16;
constexpr int patchSide = 4;  // source sample intervals across a finest patch
constexpr int rootLevel = 10; // (4096/4) finest patches per side
constexpr int leaves = 1 << rootLevel;
static_assert(leaves * patchSide == gridSide);
constexpr double smallestSpan = gridStep * patchSide;
constexpr double morphStart = .75;
constexpr double minDensity = 96;
constexpr int maxPatches = 32768;
constexpr double maxViewDensity = 4096;

// A dyadic interval of length s survives until its distance reaches s*density.
// Project it through this lens, including zoom, at this render target's pitch.
inline double viewDensity(const Camera &camera, unsigned height, double floor) {
    double focal = .5 * height / std::tan(.5 * camera.verticalFov);
    // The projected edge at the split is four pixels. At the near end of
    // the same band it is twice that, before projection onto a slope.
    return std::max(floor, std::min(maxViewDensity, focal * .25));
}

struct MeshLimits {
    float density, clearanceSquared;
};

static_assert(sizeof(MeshLimits) == 2 * sizeof(float));

struct Patch {
    float x, y, step, range; // atlas sample coordinates and morph end radius (m)
};

static_assert(sizeof(Patch) == 16);

struct Range {
    uint16_t lo = 65535, hi = 0;

    void add(uint16_t h) {
        lo = std::min(lo, h);
        hi = std::max(hi, h);
    }

    void add(Range b) {
        lo = std::min(lo, b.lo);
        hi = std::max(hi, b.hi);
    }
};

struct PatchTree {
    std::vector<Range> nodes;
    int x{}, y{}; // atlas cell coordinates of this region
    const Range &at(int level, int i, int j) const;
    void build(const Terrain &field, int left, int bottom);
    double closest2(V3 p, double best2) const;
};

struct Tiles {
    std::vector<PatchTree> trees;
    void build(const Terrain &field);
    double clearance2(const Terrain &field, Point eye) const;
    // Projection and selection use a shared clearance lower bound.
    int select(const Terrain &field, const Camera &camera, double aspect, double density,
               double clearance2, std::span<Patch> result, bool cull = true,
               MeshLimits *selected = nullptr, double lateral = 0., bool occlude = false) const;
};
} // namespace fly
