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
        uint32_t xy, elevation, normal, attachment;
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
                        .096 * rng.signedUnit(),
                        .39 + .97 * rng(),
                        .79 + .41 * rng(),
                        4.25 + 9.75 * rng(),
                        2. * pi * rng()};
        }
        V3 p[rings][side];
        double relief[rings][side];
        constexpr double radius[rings]{.72,  1.035, 1.15, 1.32, 1.58, 1.89, 2.24,
                                       2.78, 3.54,  4.41, 5.75, 7.36, 9.58, 12.7};
        constexpr double rise[rings]{7.2,  4.65, 2.8,  1.28, .33,  .02,  -.09,
                                     -.14, -.16, -.18, -.21, -.26, -.32, -.49};
        constexpr double load[rings]{.03, .095, .135, .21,  .23, .20, .14,
                                     .08, .04,  .016, .007, 0.,  0.,  0.};
        constexpr double height[rings]{0.,  .04, .22, .52, .67, .67, .61,
                                       .56, .52, .48, .42, .39, .33, .13};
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
                // Start with a regular opening matching the trunk ring.
                double radial = 2. * pi * i / side;
                angle = radial + (angle - radial) * std::min(1., j * .28);
                auto branch = [&](const Root &root, double arc) {
                    double x = arc * r / (root.width * (.79 + .23 / (1. + r * r))) * 2.35;
                    double strength = root.flare * std::clamp(1.56 - 1.48 * r / root.reach, 0., 1.);
                    double ripple = .87 + .26 * std::sin(1.95 * r + root.phase);
                    return strength * ripple / (1. + x * x * (.85 + .21 * x * x));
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
                // Collapse the entire root into the original two courses at
                // long range, preserving both vertices and triangle diagonals.
                int column = (k * stemSides + side / 2) / side;
                int parent = std::max(0, 2 - j) * (stemSides + 1) + column;
                int ix = f * count + j * (side + 1) + k;
                vertices[ix] = {snorm(at.x / 16., 32767) | (snorm(at.y / 16., 32767) << 16),
                                snorm(at.z / 9., 32767) | (snorm(shade, 32767) << 16),
                                snorm(n.x, 127) | (snorm(n.y, 127) << 8) | (snorm(n.z, 127) << 16),
                                uint32_t(parent) | (uint32_t(j) << 16)};
            }
        }
    }

    RootPlate() {
        auto order = indices.begin();
        for (int j = 0; j < rings - 1; j++) {
            for (int k = 0; k < side; k++) {
                int a = j * (side + 1) + k;
                for (int b : {a + side + 1, a + side + 2, a, a, a + side + 2, a + 1}) {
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
