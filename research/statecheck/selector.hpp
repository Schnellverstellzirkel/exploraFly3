#pragma once
#include "lakes.hpp"

namespace statecheck {
using namespace fly;

// Original selector retained as an independent before/after control.
inline Plane baselinePlane(std::span<const Lake> lakes, const Camera &camera) {
    // Use one planar reflection. Fade its contribution through ties
    // so the switch itself is invisible. Other surfaces reflect sky.
    double best = .033, second = 0., level = 0.;
    for (auto &b : lakes) {
        V3 d = b.centre - camera.eye;
        if (d.z >= 0) {
            continue;
        }
        V3 offset{std::max(0., std::abs(d.x) - b.half.x), std::max(0., std::abs(d.y) - b.half.y),
                  d.z};
        double distance2 = norm2(offset);
        double area = gridStep * gridStep * b.cells;
        if (distance2 > area * 80) {
            continue;
        }
        double radius = std::sqrt(area);
        double front = dot(d, camera.axes.forward);
        double visible = std::clamp(.65 + front / std::max(20., radius), .0, 1.);
        double foreshortening = std::min(1., (-d.z + .15 * radius) / std::sqrt(distance2));
        double score = visible * foreshortening * area / (distance2 + .18 * norm2(d) + 25.);
        if (score > best) {
            second = best;
            best = score;
            level = b.centre.z;
        } else {
            second = std::max(second, score);
        }
    }
    double weight = std::clamp((best - second) / (.5 * best), 0., 1.);
    return {level, weight * weight * (3. - 2. * weight)};
}

// Same GPU contract and no extra resources. Compare support of the closest
// point and centre of each finite water rectangle before ranking planes.
inline Plane choosePlane(std::span<const Lake> lakes, const Camera &camera) {
    double best = .033, second = 0., level = 0.;
    const auto f = camera.axes.forward;
    for (const auto &lake : lakes) {
        const V3 d = lake.centre - camera.eye;
        if (d.z >= 0) {
            continue;
        }
        V3 offset{std::copysign(std::max(0., std::abs(d.x) - lake.half.x), d.x),
                  std::copysign(std::max(0., std::abs(d.y) - lake.half.y), d.y), d.z};
        double area = gridStep * gridStep * lake.cells;
        double distance2 = norm2(offset);
        if (distance2 > area * 80.) {
            continue;
        }
        double radius = std::sqrt(area);
        double front = std::max(dot(d, f), dot(offset, f));
        double visible = std::clamp(.65 + front / std::max(20., radius), 0., 1.);
        double foreshortening = std::min(1., (-d.z + .15 * radius) / std::sqrt(distance2));
        double score = visible * foreshortening * area / (distance2 + .18 * norm2(d) + 25.);
        // Components at one physical level can share the same reflection.
        if (score > best) {
            if (lake.centre.z != level) {
                second = best;
            }
            best = score;
            level = lake.centre.z;
        } else if (lake.centre.z != level) {
            second = std::max(second, score);
        }
    }
    const auto t = std::clamp((best - second) / (.5 * best), 0., 1.);
    return {level, t * t * (3. - 2. * t)};
}
} // namespace statecheck
