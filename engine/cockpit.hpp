#pragma once
#include "loft.hpp"
#include "cockpit_faces.hpp"
#include <string_view>

namespace fly::wyvern {

// Small independent subassemblies share one opaque interior draw.
void controls(Builder &b);
void cockpitframe(Builder &b);
void seatInterior(Builder &b);
void sights(Builder &b);
void sightsGlass(Builder &b);
void cockpitInstrument(Builder &b, Face face, V3 centre, V3 right, V3 up, double radius);

// Slotted heads have a continuous skirt and an open, cut recess. For
// gauge fasteners the proportions follow a raised 4BA head (BS 57).
// Low-profile fittings retain the same diameter and a shallower crown.
inline void cockpitBolt(Builder &b, V3 centre, V3 outward, double radius = .0035,
                        bool raised = false) {
    constexpr double gap = .037 / .247, half = .098 / .247, floor = .042 / .098;
    const int steps = raised ? 11 : 8;
    double h = raised ? 2. * half : .34;
    V3 n = unit(outward);
    V3 r0 = unit(cross(std::abs(n.z) < .99 ? zenith : north, n)), t0 = cross(n, r0);
    double angle = std::fmod(dot(centre, {159., 401., 283.}), pi);
    V3 r = r0 * std::cos(angle) + t0 * std::sin(angle), t = cross(n, r);
    double phase = angle / pi - std::floor(angle / pi);
    auto point = [&](double x, double y, double z, V3 normal, int tag = 0) -> uint32_t {
        uint32_t i = b.vertices.size();
        V3 p = centre + (r * x + t * y + n * (h * z)) * radius;
        b.vertices.push_back({pack(p, screws),
                              pack(unit(normal), b.occlusion),
                              {float(x), float(y), b.part, float(tag + .875 * phase)}});
        return i;
    };
    auto triangle = [&](uint32_t a, uint32_t c, uint32_t d) {
        b.indices.insert(b.indices.end(), {a, c, d});
    };
    const double arc = std::acos(gap), end = std::sqrt(1 - gap * gap);
    uint32_t base = b.vertices.size();
    // The slot ends coincide with the two gaps in the rim at ±gap.
    for (double side : {1., -1.}) {
        for (int i = 0; i <= steps; ++i) {
            double a = arc * (2. * i / steps - 1.);
            double x = side * std::cos(a), y = side * std::sin(a);
            V3 radial = r * x + t * y;
            point(x, y, 0., radial);
            point(x, y, floor, radial + n * .56);
        }
    }
    for (int i = 0; i < 2 * (steps + 1); ++i) {
        uint32_t a = base + 2 * i, c = base + 2 * ((i + 1) % (2 * (steps + 1)));
        triangle(a, c, c + 1);
        triangle(a, c + 1, a + 1);
    }
    for (double side : {1., -1.}) {
        double x = gap * side;
        auto crown = [&](double u, double v, bool wall = false) {
            double z = 1. - (1. - floor) * (u * u + v * v);
            V3 normal = wall ? r * (-side) : n + (r * u + t * v) * (2 * h * (1. - floor));
            return point(u, v, z, normal, wall ? 1 : 0);
        };
        auto hub = crown(.51 * side, 0.);
        uint32_t first = base + 1, last = first + 2 * steps;
        for (uint32_t i = first; i < last; i += 2) {
            triangle(hub, i, i + 2);
        }
        for (double y : {.61, 0., -.61}) {
            uint32_t a = crown(x, y * side);
            triangle(hub, last, a);
            last = a;
        }
        triangle(hub, last, first);
        uint32_t low = crown(x, -end * side, true), prev = crown(x, -.61 * side, true);
        for (double y : {0., .61, end}) {
            uint32_t a = crown(x, y * side, true);
            triangle(low, prev, a);
            prev = a;
        }
        base += 2 * (steps + 1);
    }
    uint32_t f = point(-gap, -end, floor, n, 2);
    point(gap, -end, floor, n, 2);
    point(gap, end, floor, n, 2);
    point(-gap, end, floor, n, 2);
    triangle(f, f + 1, f + 2);
    triangle(f, f + 2, f + 3);
}

// One tightly bounded quad per painted glyph. The same stroke atlas as
// the aircraft exterior preserves a consistent pen weight across scales.
// The supplied centre lies on the painted plate. right × up faces out.
inline void cockpitLabel(Builder &b, V3 centre, V3 right, V3 up, double height,
                         std::string_view text) {
    constexpr double pitch = 8.9, cap = 11.44;
    V3 n = unit(cross(right, up));
    V3 x = unit(right) * (pitch * height / cap), y = unit(up) * (14 * height / cap);
    V3 origin = centre + n * .00012 - x * (.5 * text.size()) - y * .5;
    for (unsigned char c : text) {
        if (c >= 'a' && c <= 'z') {
            c -= 32;
        }
        if (c > 32 && c <= 95) {
            uint32_t base = b.vertices.size();
            for (int j = 0; j < 2; ++j) {
                for (int i = 0; i < 2; ++i) {
                    V3 p = origin + x * i + y * j;
                    b.vertices.push_back({pack(p, placard),
                                          pack(n, b.occlusion),
                                          {float(i), float(j), b.part, float(c)}});
                }
            }
            b.indices.insert(b.indices.end(), {base, base + 1, base + 3, base, base + 3, base + 2});
        }
        origin += x;
    }
}
} // namespace fly::wyvern
