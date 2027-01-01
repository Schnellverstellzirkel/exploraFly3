#pragma once
#include "contact.cliff.grid.hpp"

namespace fly::contact::cliff {
// Sweep the camera's clearance box down the boom. A short cone at the
// target lets it start safely even if a wing is grazing a vertical face.
// The separating directions are the box axes, the face normal and nine
// crossed edges. Along each support the taper adds one linear inequality.
struct Ray {
    V3 p, d;
    double margin, taper;
    double end = 1.;
    V3 normal{};

    Ray(V3 from, V3 to, double gap)
        : p(from), d(to - from), margin(gap), taper(.25 * length(d)) {}

    bool accept(Bounds b) const {
        Interval t{0., end};
        return t.clip(b.low.x - p.x - margin, -d.x) && t.clip(p.x - b.high.x - margin, d.x) &&
               t.clip(b.low.y - p.y - margin, -d.y) && t.clip(p.y - b.high.y - margin, d.y) &&
               t.clip(b.low.z - p.z - margin, -d.z) && t.clip(p.z - b.high.z - margin, d.z);
    }
    bool begin(Bounds b) const { return accept(b); }

    void face(Triangle t) {
        V3 a = t.a - p, b = t.b - p, c = t.c - p;
        V3 u = b - a, v = c - a, n = cross(u, v);
        Interval s{0., end};
        auto axis = [&](V3 e) {
            double x = dot(a, e), y = dot(b, e), z = dot(c, e);
            double lo = std::min({x, y, z}), hi = std::max({x, y, z});
            double q = dot(d, e), w = std::abs(e.x) + std::abs(e.y) + std::abs(e.z);
            return s.clip(lo - w * margin, -q) && s.clip(-hi - w * margin, q) &&
                   s.clip(lo, -q - w * taper) && s.clip(-hi, q - w * taper);
        };
        if (norm2(n) < 1.e-28 || !axis(n)) {
            return;
        }
        for (auto e : {east, north, zenith}) {
            if (!axis(e) || !axis(cross(u, e)) || !axis(cross(v, e)) || !axis(cross(v - u, e))) {
                return;
            }
        }
        if (s.low < end) {
            end = s.low;
            normal = unit(dot(n, d) > 0. ? -n : n, zenith);
        }
    }
};

inline Ray probe(const Terrain &field, ContactSurface surface, V3 a, V3 b, double margin) {
    Ray ray(a, b, margin);
    visit(field, surface, Bounds::sweep(a, b, margin), ray);
    return ray;
}
} // namespace fly::contact::cliff
