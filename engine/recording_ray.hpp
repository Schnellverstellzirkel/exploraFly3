#pragma once
#include "optics.hpp"
#include <cmath>

namespace fly {
// Separate digital zoom from physical motion. The projective 3x3 block is
// K_previous R K_current^-1, with determinant (f_previous / f_current)^2.
// Send changes in centred homogeneous coordinates at the current focal
// length. Subtract the identity once here to retain subpixel precision.
inline void prepareRecordingMotion(ResolveFrame &frame, VkExtent2D size) {
    const auto &m = frame.world;
    const double determinant = dot(m.x.xyz(), cross(m.y.xyz(), m.z.xyz()));
    if (!(determinant > 0.)) {
        frame.filter.z = 0.f;
        return;
    }
    const double ratio = std::sqrt(determinant);
    const double cx = .5 * size.width, cy = .5 * size.height;
    for (auto *map : {&frame.world, &frame.body}) {
        auto delta = [&](F4 row, double centre, V3 unit) {
            return pack((row.xyz() - centre * map->z.xyz()) / ratio - unit,
                        (row.w - centre * map->z.w) / ratio);
        };
        map->x = delta(map->x, cx, {1., 0., -cx});
        map->y = delta(map->y, cy, {0., 1., -cy});
        map->z.z -= 1.f;
    }
    frame.filter.x = float(ratio);
}
} // namespace fly
