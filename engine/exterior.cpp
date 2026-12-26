#include "foil.hpp"

namespace fly::wyvern {
namespace {
void wingHardware(Builder &b, double side) {
    // Airbrake / aileron anti-buffet fence on the outboard panel.
    b.box(rail, {side * 3.82, -.937, -.429}, {.005, .354, .085}, orientation(0, rad(4)));
}

// The Python's bifurcated duct emerges above each wing root. The lip
// projects aft, so its forward edge stands proud of the fairing.
void pipe(Builder &b, double side) {
    auto point = [=](double y, double z, double height) {
        return V3{side * (halfHull(y, z) + height), y, z};
    };
    auto opening = [&](double u, double r, double depth) {
        double c = r * std::cos(u * 2 * pi), s = r * std::sin(u * 2 * pi);
        double y = pipeCenter.y + .329 * c, z = pipeCenter.z + pipeRadius * s + .025 * c;
        return point(y, z, .013 + (.204 + .142 * c) * depth);
    };
    b.patch(
        hood, 40, 6,
        [&](double u, double v) {
            double c = std::cos(u * 2 * pi), s = std::sin(u * 2 * pi);
            double y = -.86 + .868 * c, z = -.100 + .281 * s * (1 + .12 * c) + .037 * c;
            V3 p = opening(u, 1.14, .42);
            return point(
                std::lerp(y, p.y, v), std::lerp(z, p.z, v),
                std::lerp(-.006, std::abs(p.x) - halfHull(p.y, p.z), v * (1.68 - .68 * v)));
        },
        side < 0, true);
    b.detail = 0;
    b.patch(
        exhaust, 40, 3,
        [&](double u, double v) { return opening(u, 1.14 - .14 * v, .42 + .58 * v); }, side < 0,
        true);
    b.detail = 1;
    b.patch(
        exhaust, 40, 4,
        [&](double u, double v) { return opening(u, 1. - .056 * v, 1. + .035 * std::sin(pi * v)); },
        side < 0, true);
    b.detail = 2;
    b.occlusion = .26;
    b.patch(
        exhaust, 40, 4, [&](double u, double v) { return opening(u, .944 - .22 * v, 1. - v); },
        side < 0, true);
    b.occlusion = .073;
    b.patch(
        exhaust, 40, 3, [&](double u, double v) { return opening(u, .724 * (1. - v), 0.); },
        side < 0, true);
    b.occlusion = 1;
    b.detail = 0;
}
} // namespace

void Builder::exterior() {
    for (double side : {-1., 1.}) {
        pipe(*this, side);
        wingHardware(*this, side);
    }
}
} // namespace fly::wyvern
