#pragma once
#include "lakes.hpp"

namespace statecheck {
using namespace fly;

struct Site {
    double z, score;
};

// A continuous confidence kernel in the shader's own vertical units.
// The sea is always a separate physical plane.
inline double ramp(double t) {
    t = std::clamp(t, 0., 1.);
    return t * t * (3. - 2. * t);
}

template <bool support = true, bool edge = true, bool perspective = false>
inline Site visibility(const Lake &b, const Camera &camera) {
    V3 d = b.centre - camera.eye;
    if (d.z >= 0) {
        return {};
    }
    double x = std::max(0., std::abs(d.x) - b.half.x);
    double y = std::max(0., std::abs(d.y) - b.half.y);
    double area = gridStep * gridStep * b.cells;
    double near = x * x + y * y, distance2 = near + d.z * d.z;
    if (!perspective && distance2 > area * 80.) {
        return {};
    }
    double radius = std::sqrt(area);
    double front = dot(d, camera.axes.forward);
    if constexpr (support) {
        double nearest =
            dot({std::copysign(x, d.x), std::copysign(y, d.y), d.z}, camera.axes.forward);
        // A camera horizontally inside the lake extent can see it even
        // when the centre is behind it. Retain the centre test farther out.
        front += std::max(0., nearest - front) * ramp(1. - near / area);
    }
    double cosine = std::clamp(.65 + front / std::max(20., radius), 0., 1.);
    double incline = std::min(1., (-d.z + .15 * radius) / std::sqrt(distance2));
    if constexpr (edge) {
        incline = std::min(1., -d.z / std::sqrt(distance2));
    }
    double score = cosine * incline * area / (distance2 + .18 * norm2(d) + 25.);
    if constexpr (perspective) {
        const double axis = std::max(0., dot(d, camera.axes.forward));
        const double fraction = distance2 / (area + distance2);
        score *= 1. - fraction * (1. - axis * axis / norm2(d));
    }
    return {b.centre.z, score};
}

template <bool support, bool edge>
inline Plane compatiblePlane(const Terrain &, std::span<const Lake> lakes, const Camera &camera,
                             double) {
    Site best{0., .033};
    for (auto &b : lakes) {
        Site site = visibility<support, edge>(b, camera);
        if (site.score > best.score) {
            best = site;
        }
    }
    double competitor = best.z == 0 ? 0. : .033;
    double mean = 0., weight = 0.;
    for (auto &b : lakes) {
        Site site = visibility<support, edge>(b, camera);
        if (site.score <= .5 * best.score) {
            continue;
        }
        double separate = best.z == 0. ? 1. : ramp((std::abs(site.z - best.z) - .75) / (4. - .75));
        competitor = std::max(competitor, site.score * separate);
        double confidence = ramp(2. * site.score / best.score - 1.) * (1. - separate);
        mean += (site.z - best.z) * confidence;
        weight += confidence;
    }
    return {best.z + mean / std::max(1., weight),
            ramp(2. * (best.score - competitor) / best.score)};
}
} // namespace statecheck
