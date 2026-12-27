#pragma once
#include "branches_private.hpp"
#include <algorithm>
#include <cmath>

namespace fly::branches {
// One continuous surface from the vertical stem through the load bearing
// flutes to the lateral roots. Coordinates are in local stem radii. All
// templates share one index buffer and instances vary independently.
struct RootPlate {
    static constexpr int forms = 24, spokes = 7, sectors = 8, side = spokes * sectors, rings = 14;
    static constexpr int count = (side + 1) * rings;
    static constexpr int indexCount = (rings - 1) * side * 6;

    struct Vertex {
        uint32_t xy, elevation, normal, material;
    };

    static_assert(sizeof(Vertex) == 16);
    std::array<Vertex, count * forms> vertices;
    std::array<uint16_t, indexCount> indices;

    static uint32_t snorm(double a, int max) {
        return uint32_t(std::lround(max * std::clamp(a, -1., 1.))) & uint32_t(2 * max + 1);
    }

    struct Root {
        double heading, direction, bend, flare, width, reach, phase;

        double bearing(double r) const {
            return heading + direction * std::min(1., .11 * r) +
                   bend * std::sin(.71 * r + phase) * r / (2. + r);
        }
    };

    void grow(int f) {
        detail::Random rng{0x5624adU + uint32_t(f) * 1291u};
        std::array<Root, spokes> roots;
        for (int i = 0; i < spokes; i++) {
            // Keep the angular map strictly ordered even through a bend.
            roots[i] = {(i + .21 * rng.signedUnit()) * (2. * pi / spokes),
                        .112 * rng.signedUnit(),
                        .080 * rng.signedUnit(),
                        .39 + .92 * rng(),
                        .79 + .41 * rng(),
                        3.25 + 8.45 * rng(),
                        2. * pi * rng()};
        }
        V3 p[rings][side];
        double relief[rings][side];
        constexpr double radius[rings]{.72,  1.035, 1.15, 1.32, 1.58, 1.89, 2.24,
                                       2.78, 3.54,  4.41, 5.75, 7.36, 9.58, 12.7};
        constexpr double rise[rings]{7.2, 4.75, 3.20, 1.91,  .96,  .53,  .27,
                                     .11, .015, -.09, -.167, -.23, -.33, -.49};
        constexpr double load[rings]{.03, .095, .16,  .205, .172, .12, .064,
                                     .03, .015, .006, 0.,   0.,   0.,  0.};
        constexpr double height[rings]{0.,  .04, .21, .33,  .41, .42, .4,
                                       .36, .33, .30, .275, .25, .19, .09};
        for (int j = 0; j < rings; j++) {
            double r = radius[j];
            for (int i = 0; i < side; i++) {
                int k = i / sectors;
                auto &a = roots[k], &b = roots[(k + 1) % spokes];
                double start = a.bearing(r), end = b.bearing(r) + (k + 1 == spokes ? 2. * pi : 0.);
                // Concentrate samples on the path of a root as it narrows.
                double s = double(i % sectors) / sectors;
                double t = s - std::min(.15, .021 * r) * std::sin(2. * pi * s);
                double angle = start + t * (end - start);
                auto branch = [&](const Root &root, double arc) {
                    double x = arc * r / (root.width * (.78 + .22 / (1. + r * r))) * 2.21;
                    double strength = root.flare * std::clamp(1.7 - 1.6 * r / root.reach, 0., 1.);
                    double ripple = .88 + .16 * std::sin(1.95 * r + root.phase);
                    return strength * ripple / (1. + x * x);
                };
                double prominence = branch(a, angle - start) + branch(b, end - angle);
                double lobe =
                    .046 * std::sin(angle * 5. + .43 * r) + .022 * std::cos(angle * 13. - .57 * r);
                double d = r + load[j] * prominence + std::min(.16, r * .68) * lobe * 8. +
                           .017 * rng.signedUnit();
                double z = rise[j] + height[j] * prominence + .030 * rng.signedUnit();
                p[j][i] = {d * std::cos(angle), d * std::sin(angle), z};
                relief[j][i] = prominence;
            }
        }
        for (int j = 0; j < rings; j++) {
            for (int k = 0; k <= side; k++) {
                int i = k % side;
                V3 at = p[j][i];
                V3 inward = p[std::max(0, j - 1)][i] - p[std::min(j + 1, rings - 1)][i];
                V3 around = p[j][(i + 1) % side] - p[j][(i + side - 1) % side];
                V3 n = unit(cross(around, inward), zenith);
                double shade =
                    .62 + .21 * std::min(1., relief[j][i]) + .15 * std::min(1., at.z * .36);
                double u = k / double(side), v = j / double(rings - 1);
                int ix = f * count + j * (side + 1) + k;
                vertices[ix] = {snorm(at.x / 16., 32767) | (snorm(at.y / 16., 32767) << 16),
                                snorm(at.z / 9., 32767) | (snorm(shade, 32767) << 16),
                                snorm(n.x, 127) | (snorm(n.y, 127) << 8) | (snorm(n.z, 127) << 16),
                                uint32_t(u * 65535 + .5) | (uint32_t(v * 65535 + .5) << 16)};
            }
        }
    }

    RootPlate() {
        auto order = indices.begin();
        for (int j = 0; j < rings - 1; j++) {
            for (int k = 0; k < side; k++) {
                int a = j * (side + 1) + k;
                for (int b : {a, a + side + 1, a + 1, a + 1, a + side + 1, a + side + 2}) {
                    *order++ = uint16_t(b);
                }
            }
        }
        for (int f = 0; f < forms; f++) {
            grow(f);
        }
    }
};
} // namespace fly::branches
