#pragma once
#include "space.hpp"
#include "villages_clearance.hpp"

namespace fly::village {
// The same local distance competition used by meadow.glsl. Allocation
// and trigonometry are per holding, never per frame or per stem sample.
struct FieldFrame {
    V3 centre, along, across;
    double a, b, scale;

    explicit FieldFrame(const Meadow &m)
        : centre{m.x, m.y}, along{std::cos(m.angle), std::sin(m.angle)},
          across(cross(zenith, along)), a(m.a), b(m.b), scale(std::min({48., a, b})) {}

    double score(V3 p) const {
        V3 delta = p - centre;
        double x = std::abs(dot(delta, along)), y = std::abs(dot(delta, across));
        double u = x / a, v = y / b, minor = std::min(u, v);
        return std::min({a - x, b - y, (1. - std::max(u, v) - .066 * minor * minor) * scale});
    }

    // Follow a radial transect to the first change of land use. Each
    // adjacent holding cuts its own shape out of this one. Stop at the
    // inner edge when there is a second patch further down the ray.
    V3 edge(V3 ray, std::span<const FieldFrame *const> neighbours) const {
        auto ours = [&](double t) {
            V3 q = centre + ray * t;
            double own = score(q);
            if (own <= 0.) {
                return false;
            }
            for (auto other : neighbours) {
                if (other->score(q) > own) {
                    return false;
                }
            }
            return true;
        };
        double lo = 0., hi = .25;
        while (hi < 1. && ours(hi)) {
            lo = hi;
            hi += .25;
        }
        for (int i = 0; i < 5; ++i) {
            double t = .5 * (lo + hi);
            if (ours(t)) {
                lo = t;
            } else {
                hi = t;
            }
        }
        return centre + .5 * (lo + hi) * ray;
    }
};
} // namespace fly::village
