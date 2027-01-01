#pragma once
#include "spray.hpp"

namespace fly::branches::detail {
// One year's lateral growth with alternate short shoots. Geometry is
// specified in millimetres and projected at atlas build time only.
inline Spray dwarfBirch() {
    Spray plant;
    Random rng{0x730d9673u};
    auto blade = [&](V3 base, V3 axis, double radius) {
        V3 x = unit(cross(axis, zenith), east);
        V3 y = cross(axis, x);
        double roll = 1.36 * rng.signedUnit();
        V3 side = x * std::cos(roll) + y * std::sin(roll);
        V3 normal = cross(side, axis);
        double width = radius * (1.00 + .20 * rng.signedUnit());
        double arch = .14 + .19 * rng();
        double gain = .69 + .39 * rng();
        unsigned centre = unsigned(plant.vertices.size());
        plant.vertices.push_back({base + axis * radius, normal, gain, 0., 0., .5});
        for (int i = 0; i < 10; ++i) {
            double a = 2. * pi * i / 10.;
            double u = std::sin(a), v = std::cos(a);
            auto p = base + axis * (radius * (1. + v)) + side * (width * u) +
                     normal * (radius * arch * (u * u - .46 * v * v));
            auto n = unit(normal + axis * (.92 * v * arch) - side * (2. * arch * u));
            plant.vertices.push_back({p, n, gain, 0., u, .5 + .5 * v});
        }
        for (unsigned j = 0; j < 10; j++) {
            plant.join(centre, centre + 1 + j, centre + 1 + (j + 1) % 10);
        }
    };
    auto branch = [&](V3 p, V3 q, int count) {
        V3 axis = unit(q - p), across = unit(cross(axis, zenith), east);
        plant.stem(p, q, .89, .41);
        for (int i = 0; i < count; ++i) {
            V3 base = p + (q - p) * ((i + .5 + .19 * rng.signedUnit()) / count);
            V3 shoot = unit(axis * (.52 + .44 * rng.signedUnit()) + across * (i % 2 ? 1. : -1.) +
                            zenith * (.63 * rng.signedUnit()));
            auto foot = base + shoot * (1. + 2. * rng());
            plant.stem(base, foot, .33, .24);
            blade(foot, shoot, 5. + 2.5 * rng());
        }
    };
    V3 tip{4., 225., 8.};
    plant.stem({}, tip, 2.4, .84);
    for (int i = 0; i < 10; ++i) {
        double t = (i + 1.35 + .27 * rng.signedUnit()) * .078;
        V3 base = tip * t;
        double side = i % 2 ? 1. : -1.;
        V3 top = base + V3{side * (94. - 36. * t + 9. * rng.signedUnit()),
                           75. - 41. * t + 8. * rng.signedUnit(), 42. * rng.signedUnit()};
        branch(base, top, 12);
        V3 elbow = base + (top - base) * .51;
        branch(elbow, elbow + V3{6. * side, 51., 28. * rng.signedUnit()}, 7);
    }
    branch(tip * .74, tip + V3{-9., 5., 12.}, 11);
    for (auto &v : plant.vertices) {
        v.p.y *= Spray::lengthMM / 250.;
    }
    return plant;
}
} // namespace fly::branches::detail
