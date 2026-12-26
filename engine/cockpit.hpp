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

// A low domed slotted head. The rim starts at the support and the head
// meets it at a different normal. No hidden end cap or duplicated seam.
inline void cockpitBolt(Builder &b, V3 centre, V3 outward, double radius = .0035) {
    constexpr int sides = 10;
    V3 n = unit(outward);
    V3 r = unit(cross(std::abs(n.z) < .99 ? zenith : north, n));
    V3 t = cross(n, r);
    // Keep the slot fixed when the camera or the part moves.
    float turn = float(std::fmod(dot(centre, {159., 401., 283.}), pi));
    uint32_t base = b.vertices.size();
    auto vertex = [&](V3 p, V3 normal, double x, double y) {
        b.vertices.push_back({pack(p, screws), pack(normal, b.occlusion),
                              {float(.5 + .5 * x), float(.5 + .5 * y), b.part, turn}});
    };
    vertex(centre + n * (.34 * radius), n, 0, 0);
    for (int i = 0; i < sides; ++i) {
        double a = i * (2 * pi / sides), x = std::cos(a), y = std::sin(a);
        V3 radial = r * x + t * y;
        vertex(centre + (radial * .81 + n * .265) * radius, unit(n + radial * .29),
               x * .81, y * .81);
        vertex(centre + radial * radius, unit(radial + n * .33), x, y);
        uint32_t u = base + 1 + 2 * i, v = base + 1 + 2 * ((i + 1) % sides);
        b.indices.insert(b.indices.end(), {base, u, v, u, u + 1, v + 1, u, v + 1, v});
    }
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
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c > 32 && c <= 95) {
            uint32_t base = b.vertices.size();
            for (int j = 0; j < 2; ++j) {
                for (int i = 0; i < 2; ++i) {
                    V3 p = origin + x * i + y * j;
                    b.vertices.push_back({pack(p, placard), pack(n, b.occlusion),
                                          {float(i), float(j), b.part, float(c)}});
                }
            }
            b.indices.insert(b.indices.end(), {base, base + 1, base + 3, base, base + 3, base + 2});
        }
        origin += x;
    }
}
} // namespace fly::wyvern
