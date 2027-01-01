#include "shoreflora_bush.hpp"
#include "branches_private.hpp"
#include "dwarf_birch.hpp"

namespace fly::shore {
namespace {
using namespace branches::detail;

uint32_t signedBits(double v, int cap) {
    return uint32_t(int(std::round(std::clamp(v, -1., 1.) * cap))) & uint32_t(2 * cap + 1);
}

// Nine directions integrate the same local leaf access as the vertex
// shader. Rotational symmetry reduces the six azimuths to three pairs.
double skyAccess(V3 p, bool tall) {
    double r = std::hypot(p.x, p.y) / .41;
    double v = (std::max(0., p.z) - (tall ? .34 : .24)) / (tall ? .32 : .22);
    double scale = 1. / std::sqrt(std::max(1., r * r + v * v));
    r *= scale;
    v *= scale;
    double sky = 0.;
    for (double z : {.1127016653792583, .5, .8872983346207417}) {
        double x = std::sqrt(1. - z * z) / .41, y = z / (tall ? .32 : .22);
        double a = x * x + y * y, weight = (z == .5 ? 8. : 5.) / 54.;
        double gap = tall ? .04 + z * (.68 - .51 * z) : .11 + z * (.72 - .61 * z);
        for (double cosine : {-.8660254037844386, 0., .8660254037844386}) {
            double b = x * r * cosine + y * v;
            double run = (std::sqrt(std::max(0., b * b + a * (1. - r * r - v * v))) - b) / a;
            sky += weight * std::lerp(std::exp2(-(tall ? 3.0 : 4.3) * std::max(0., run)), 1., gap);
        }
    }
    return sky;
}

// Reuse the branch atlas and vertex decoder. Positive tint denotes a spray.
// The stems use a dark woody limb, with no mature silver bark at this scale.
branches::Vertex point(V3 p, V3 n, int tile, double u, double v, double tint, bool tall) {
    auto atlas = [](int cell, double t) {
        return uint32_t(std::round((cell * tileSize + edge + extent * t) *
                                   (65535. / branches::Library::width)));
    };
    auto sky = skyAccess(p, tall);
    uint32_t xy = signedBits(p.x / 1.5, 32767) | (signedBits(p.y / 1.5, 32767) << 16);
    uint32_t z = signedBits(p.z / 1.125, 32767) | (uint32_t(sky * 255 + .5) << 16);
    uint32_t normal = signedBits(n.x, 127) | (signedBits(n.y, 127) << 8) |
                      (signedBits(n.z, 127) << 16) | (signedBits(tint, 127) << 24);
    return {xy, z, normal, atlas(tile & 3, u) | (atlas(tile >> 2, v) << 16)};
}

// The existing six vertices normally follow the shoot length. Turning
// the same strip across a fork lets two sprays rise out of the plane,
// with their shared edge exactly on the woody branch.
void fork(branches::Vertex *&next, V3 base, V3 run, V3 width, V3 out, Random &r) {
    V3 span = unit(width), axis = unit(run);
    V3 face = unit(cross(span, axis));
    if (face.z < 0.) {
        face = -face;
    }
    double fold = .29 + .58 * r();
    double gain = .89 + .15 * r.signedUnit();
    double flip = r() > .5 ? 1. : -1.;
    for (int col = -1; col <= 1; ++col) {
        double j = col * fold;
        double twist = .36 * col * r.signedUnit();
        for (int edge = 0; edge < 2; ++edge) {
            double t = edge;
            double a = j + twist * t;
            V3 lateral = span * std::cos(a) + face * std::sin(a);
            double bend = .47 + .12 * r.signedUnit();
            V3 p = base + t * run + lateral * (bend * length(width) * col);
            V3 n = unit(out * .52 + zenith * (.14 + .53 * t) + lateral * (.41 * col) + face * .28);
            auto v = point(p, n, 15, .5 + .5 * flip * col, t, gain * (.89 + .10 * t), false);
            // Roll of the leaf image in the upper-hemisphere frame
            // used for the optical normal, in the spare vertex byte.
            V3 z = unit(n + zenith * 1.16);
            V3 x = east - (z + zenith) * (z.x / (1. + z.z));
            double roll = std::atan2(flip * dot(lateral, cross(z, x)), flip * dot(lateral, x));
            uint32_t angle = uint32_t(std::round(255. * (.5 + roll / (2. * pi))));
            v.heightLight |= angle << 24u;
            *next++ = v;
        }
    }
}

// A curved blade is small enough for its interpolated normal to carry
// the arch. Its quad also covers the short stalk from the actual node.
// All vertices are in the same mm coordinates as the atlas ray caster.
void terminal(Shrubs &out) {
    unsigned used = 0;
    auto next = out.terminals.begin();
    auto quad = [&](unsigned a, unsigned b, unsigned c, unsigned d) {
        for (auto i : {a, b, c, c, b, d}) {
            *next++ = uint16_t(i);
        }
    };
    auto vertex = [&](V3 p, V3 n, double gain, double u = 0., double v = 0.) {
        uint32_t xy = signedBits(p.x / 128., 32767) | (signedBits(p.y / 256., 32767) << 16);
        uint32_t z = signedBits(p.z / 128., 32767);
        uint32_t normal = signedBits(n.x, 127) | (signedBits(n.y, 127) << 8) |
                          (signedBits(n.z, 127) << 16) | (signedBits(gain * .5, 127) << 24);
        uint32_t uv = signedBits(u * .5, 32767) | (signedBits(v * .5, 32767) << 16);
        out.shoot[used++] = {xy, z, normal, uv};
    };
    auto stem = [&](V3 a, V3 b, double w0, double w1) {
        V3 axis = unit(b - a), x = unit(cross(axis, zenith), east), y = cross(axis, x);
        unsigned first = used;
        for (int i = 0; i < 3; i++) {
            double phi = i * (2. * pi / 3.);
            V3 n = x * std::cos(phi) + y * std::sin(phi);
            vertex(a + n * w0, n, -.58);
            vertex(b + n * w1, n, -.58);
        }
        for (unsigned i = 0; i < 6; i += 2) {
            unsigned k = (i + 2) % 6;
            quad(first + i, first + i + 1, first + k, first + k + 1);
        }
    };
    auto leaf = [&](V3 parent, V3 base, V3 axis, V3 side, V3 normal, double r, double w,
                    double arch, double gain) {
        unsigned first = used;
        double low = -1. - length(base - parent) / r;
        for (double v : {low, 1.}) {
            for (double u : {-1., 1.}) {
                V3 p = (v < 0. ? parent : base + axis * (2. * r)) + side * (u * w);
                V3 n = normal + axis * (.92 * v * arch) - side * (2. * arch * u);
                vertex(p, n / std::sqrt(1. + 6. * arch * arch), gain, u, v);
            }
        }
        quad(first, first + 1, first + 2, first + 3);
    };
    dwarfShoot(stem, leaf);
    assert(used == shootVertices && next == out.terminals.end());
}

void shrub(branches::Vertex *next, F4 *cluster, Random &r, bool tall, bool dwarf) {
    double height = (tall    ? .69
                     : dwarf ? .40
                             : .48) *
                    (1. + (dwarf ? .201 : .105) * r.signedUnit());
    double lean = .068 * r.signedUnit();
    for (int stem = 0; stem < stems; ++stem) {
        // Six leaders from the same stool. The outer ones lie farther
        // down and turn upward, the inner leader closes the overhead gap.
        double angle = stem * 2.39996323 + .275 * r.signedUnit();
        V3 radial{std::cos(angle), std::sin(angle), 0};
        V3 tangent = cross(zenith, radial);
        double radius = (stem == 0 ? .04 : .274 + .076 * r.signedUnit());
        double h = height * (stem == 0 ? .75 : .62 + .147 * r.signedUnit());
        V3 centres[3] = {radial * .029 - zenith * .043,
                         radial * (.66 * radius) + tangent * (.062 * r.signedUnit()) +
                             zenith * (.38 * h),
                         radial * radius + V3{lean, 0, h}};
        for (int i = 0; i < 3; ++i) {
            V3 axis = unit(centres[std::min(i + 1, 2)] - centres[std::max(i - 1, 0)]);
            V3 x = unit(cross(axis, tangent)), y = cross(axis, x);
            double width = .010 - .004 * i;
            for (int j = 0; j < 3; ++j) {
                double phi = j * 2. * pi / 3.;
                auto n = x * std::cos(phi) + y * std::sin(phi);
                *next++ = point(centres[i] + n * width * (dwarf ? .72 : 1.), n,
                                bark(branches::birch), 0., 0., -.28, tall);
            }
        }
        // Alternating side shoots connect to the actual polygonal leader.
        // Each spray has two strips. Orientation and arch vary by whorl.
        V3 mean{};
        double area = 0.;
        for (int j = 0; j < shoots; ++j) {
            bool tip = j == shoots - 1;
            double f = tip ? 2. : .53 + .313 * j + .066 * r.signedUnit();
            int k = std::min(int(f), 1);
            auto base = centres[k] + (centres[k + 1] - centres[k]) * (f - k);
            double side = j % 2 ? 1. : -1.;
            V3 outward =
                unit(radial * (.53 + .27 * r.signedUnit()) +
                     tangent * (tip ? .19 * r.signedUnit() : side * (.83 + .18 * r.signedUnit())));
            double spread = (tip ? .122 : .208 + .042 * r.signedUnit());
            if (stem == 0 && tip) {
                spread = .032;
            }
            V3 run =
                outward * spread + zenith * (height * ((tip ? .32 : .256) + .075 * r.signedUnit()));
            auto direction = unit(run);
            V3 across = unit(cross(zenith, direction), tangent);
            double roll = r.signedUnit() * 1.14;
            V3 width = (across * std::cos(roll) + cross(direction, across) * std::sin(roll)) *
                       (.325 + .054 * r.signedUnit());
            // Leaf-bearing shoot centre, weighted by projected ribbon area.
            double mass = length(run) * length(width);
            mean += (base + run * .5 - zenith * (dwarf ? -.014 : .019)) * mass;
            area += mass;
            if (dwarf) {
                fork(next, base, run, width, outward, r);
                continue;
            }
            auto tile = spray(branches::birch, tip ? 2 : int(r() > .5));
            double shade = .801 + .081 * r.signedUnit();
            for (int i = 0; i <= 2; ++i) {
                double t = .5 * i;
                auto centre = base + run * t - zenith * (.029 * 4. * t * (1. - t));
                for (int s = 0; s < 2; ++s) {
                    double u = s ? .5 : -.5;
                    auto p = centre + width * u;
                    auto n = unit(outward * .69 + zenith * (.18 + .59 * t) + unit(width) * u);
                    *next++ = point(p, n, tile, .5 + u, t, shade * (.91 + .17 * t), tall);
                }
            }
        }
        cluster[stem] = pack(mean / area);
    }
}
} // namespace

Shrubs coppice() {
    Shrubs out{};
    terminal(out);
    Random random{0x2d531a83u};
    for (int i = 0; i < forms; ++i) {
        shrub(out.vertices.data() + i * bushVertices, out.centres.data() + i * stems, random,
              i < bushes && i >= bushes / 2, i >= bushes);
    }
    auto next = out.indices.data();
    auto quad = [&](int a, int b, int c, int d) {
        for (int v : {a, b, c, c, b, d}) {
            *next++ = uint16_t(v);
        }
    };
    for (int stem = 0; stem < stems; ++stem) {
        int base = stem * (9 + 6 * shoots);
        for (int i = 0; i < 2; ++i) {
            for (int j = 0; j < 3; ++j) {
                int a = base + 3 * i + j, b = base + 3 * i + (j + 1) % 3;
                quad(a, b, a + 3, b + 3);
            }
        }
        for (int j = 0; j < shoots; ++j) {
            for (int i = 0; i < 2; ++i) {
                int a = base + 9 + 6 * j + 2 * i;
                quad(a, a + 1, a + 2, a + 3);
            }
        }
    }
    return out;
}
} // namespace fly::shore
