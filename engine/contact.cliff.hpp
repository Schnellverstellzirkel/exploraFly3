#pragma once
#include "cliff_exposure.hpp"
#include "contact.detail.hpp"
#include "contact.motion.hpp"
#include "joint.hpp"

namespace fly::contact::cliff {
// The two signed SNORM channels are decoded onto [-4,4]. No combination
// of interpolation weights, including on the pinned edges, can add more
// than this much displacement in the two horizontal chart coordinates.
inline double reach(const joint::Exposure &map) {
    using namespace joint;
    const auto g = map.gain;
    double slip = 4. * (std::abs(g.x) + std::abs(g.y) + std::abs(g.z));
    return slip * std::hypot(std::abs(dualU.x) + std::abs(dualV.x),
                             std::abs(dualU.y) + std::abs(dualV.y)) + cushion;
}

inline const joint::Exposure *enabled(ContactSurface surface) {
    if (!surface.detailed || !surface.lakes) {
        return nullptr;
    }
    auto map = surface.lakes->cliffs.get();
    return map && map->charts ? map : nullptr;
}

inline Bounds expand(Bounds box, double pad) {
    V3 span{pad, pad, 0.};
    return {box.low - span, box.high + span};
}

// Check the same 40 m windows as the strip dispatch. An ordinary tick
// overlaps at most four, even with the displaced neighbours included.
inline bool nearby(const Terrain &field, const joint::Exposure &map, Bounds box) {
    auto range = Footprint::cover(field, expand(box, reach(map)));
    for (int j = (range.y0 / patchSide) * patchSide; j < range.y1; j += patchSide) {
        for (int i = (range.x0 / patchSide) * patchSide; i < range.x1; i += patchSide) {
            if (map.at(i, j)) {
                return true;
            }
        }
    }
    return false;
}

// Queries work in metres relative to the SW survey sample.
double height(const Terrain &, ContactSurface, V3 p);
void sweep(const Terrain &, ContactSurface, const Body &, const Segment &, Witness &);
} // namespace fly::contact::cliff
