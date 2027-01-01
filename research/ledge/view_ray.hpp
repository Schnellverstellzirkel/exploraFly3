#pragma once
#include "projected.hpp"

namespace fly::ledge {
// The depth pass projects each vertex onto the eye's tangent chart. At
// 2 km this displacement is already 31 cm. The occlusion query lives
// in the original metric terrain frame, with the original face normal.
inline double drop(V3 v) {
    constexpr double radius = 6371000.;
    double q = v.x * v.x + v.y * v.y;
    return q / (radius + std::sqrt(radius * radius - q));
}

struct ViewRay : Ray {
    using Ray::Ray;
    Triangle receiver;
    V3 geometric, contact;
    double low{}, high{};

    bool accept(Bounds b) const {
        b.low.z -= high;
        b.high.z -= low;
        return Ray::accept(b);
    }
    bool begin(Bounds b) const { return accept(b); }

    void face(Triangle t) {
        auto shifted = [&](V3 q) { return q - zenith * drop(q - p); };
        Triangle projected{shifted(t.a), shifted(t.b), shifted(t.c)};
        double before = end;
        Ray::face(projected);
        if (end < before) {
            // Recover the exact point on the original triangle, even
            // when the triangle is vertical or faces downward.
            auto u = projected.b - projected.a, v = projected.c - projected.a;
            auto n = cross(u, v), q = (p - projected.a) + d * end;
            double x = dot(cross(q, v), n) / norm2(n);
            double y = dot(cross(u, q), n) / norm2(n);
            receiver = t;
            contact = t.a + (t.b - t.a) * x + (t.c - t.a) * y;
            geometric = unit(cross(t.b - t.a, t.c - t.a), {});
        }
    }

    bool trace(const World &w, double near, Projected *mesh) {
        // Skip empty boxes in long views. A segment's projection and
        // heights are only a search bound. Every narrow test uses the
        // original full ray, preserving first contact across boundaries.
        double length = fly::length(d);
        double span = reach(*w.guard.cliffs);
        for (double t = near; t < length; t += 32.) {
            auto a = d * (t / length), b = d * std::min(1., (t + 32.) / length);
            low = drop(a) - .001;
            high = drop(b) + .001;
            auto box = Bounds::sweep(p + a, p + b, .001);
            box.low.z += low;
            box.high.z += high;
            if (box.high.z < 0.) {
                break;
            }
            if (box.low.z > relief(w.field, expand(box, mesh ? mesh->padding(box) : span)).high) {
                continue;
            }
            if (mesh) {
                mesh->visit(box, *this);
            } else {
                visit(w.field, {&w.guard}, box, *this, d);
            }
            if (end * length <= t + 32.) {
                return end < 1.;
            }
        }
        return end < 1.;
    }
};
} // namespace fly::ledge
