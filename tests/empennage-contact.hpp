#pragma once
#include "loft.hpp"
#include <cstdio>

namespace fly::wyvern {
namespace {
// Orthographic charts. On the belly and tailplane compare z over x,y.
// On the fin compare x over z,y. In all cases positive is outwards.
struct Cover {
    V3 p[3];

    double area() const { return std::abs(cross(p[1] - p[0], p[2] - p[0]).z) * .5; }

    bool separate(const Cover &b) const {
        return std::min({p[0].x, p[1].x, p[2].x}) >= std::max({b.p[0].x, b.p[1].x, b.p[2].x}) ||
               std::min({p[0].y, p[1].y, p[2].y}) >= std::max({b.p[0].y, b.p[1].y, b.p[2].y});
    }

    // Clip the hardware against the projected parent triangle. Separation
    // is affine on each intersection, hence minimal at one of its corners.
    double overlap(const Cover &parent, double &minimum) const {
        if (separate(parent) || parent.separate(*this)) {
            return 0.;
        }
        auto &q = parent.p;
        auto n = cross(q[1] - q[0], q[2] - q[0]);
        if (std::abs(n.z) < 1e-14) {
            return 0.;
        }
        std::array<V3, 8> poly{p[0], p[1], p[2]};
        int count = 3;
        for (int i = 0; i < 3 && count >= 3; ++i) {
            auto a = q[i], e = q[(i + 1) % 3] - a;
            auto sign = [&](V3 v) { return cross(e, v - a).z * std::copysign(1., n.z); };
            auto input = poly;
            int size = count;
            count = 0;
            V3 u = input[size - 1];
            double du = sign(u);
            for (int j = 0; j < size; ++j) {
                V3 v = input[j];
                double dv = sign(v);
                if ((du < 0 && dv > 0) || (du > 0 && dv < 0)) {
                    poly.at(count++) = u + (v - u) * (du / (du - dv));
                }
                if (dv >= 0) {
                    poly.at(count++) = v;
                }
                du = dv;
                u = v;
            }
        }
        double result = 0;
        for (int i = 2; i < count; ++i) {
            result += std::abs(cross(poly[i - 1] - poly[0], poly[i] - poly[0]).z) * .5;
        }
        if (result > 1e-15) {
            for (int i = 0; i < count; ++i) {
                minimum = std::min(minimum, dot(n, poly[i] - q[0]) / n.z);
            }
        }
        return result;
    }
};

struct Contact {
    Builder parent;

    struct Measure {
        double covered{}, total{}, minimum = 10.;
    };

    std::array<Measure, 5> zones{};

    Contact() {
        parent.fuselage();
        parent.empennage();
    }

    void add(int zone, Vertex a, Vertex b, Vertex c) {
        int id = int(a.param.z);
        int material = zone < 2 ? body : id == 14 ? fin : tailplane;
        auto axis = [&](V3 x) { return id == 14 ? x.x : x.z; };
        auto chart = [&](V3 x) {
            return V3{id == 14 ? x.z : x.x, x.y, std::copysign(1., axis(a.normal.xyz())) * axis(x)};
        };
        Cover piece{{chart(a.point.xyz()), chart(b.point.xyz()), chart(c.point.xyz())}};
        auto &measure = zones[zone];
        measure.total += piece.area();
        for (size_t i = 0; i < parent.indices.size(); i += 3) {
            const auto &s = parent.vertices[parent.indices[i]];
            if (int(s.point.w) != material || int(s.param.z) != id ||
                axis(s.normal.xyz()) * axis(a.normal.xyz()) <= 0) {
                continue;
            }
            auto point = [&](size_t k) {
                return chart(parent.vertices[parent.indices[i + k]].point.xyz());
            };
            Cover base{{point(0), point(1), point(2)}};
            measure.covered += piece.overlap(base, measure.minimum);
        }
    }

    bool valid() const {
        bool ok = true;
        for (auto m : zones) {
            printf("Tessellated margin %.3f mm, covered area %.7f / %.7f m2\n", m.minimum * 1000,
                   m.covered, m.total);
            ok &= m.total > .001 && std::abs(m.total - m.covered) < 1e-7 && m.minimum > .00005 &&
                  m.minimum < .005;
        }
        return ok;
    }
};
} // namespace
} // namespace fly::wyvern
