#include "hinges.hpp"

namespace fly::wyvern {
namespace {
// Leading edge, trailing edge and chord datum against span. The inverted
// gull changes direction by the fold. The tips are rounded in plan view.
const Loft<12> plan({{{0., {1.70, -1.69, -.473}},
                      {.85, {1.62, -1.60, -.497}},
                      {1.30, {1.57, -1.54, -.523}},
                      {2.65, {1.40, -1.47, -.573}},
                      {3.82, {1.26, -1.323, -.467}},
                      {4.67, {1.15, -1.15, -.402}},
                      {5.60, {1.03, -.925, -.325}},
                      {6.06, {.967, -.74, -.294}},
                      {6.40, {.849, -.504, -.276}},
                      {6.62, {.625, -.28, -.262}},
                      {6.69, {.39, .005, -.256}},
                      {span * .5, {.212, .211, -.255}}}});
} // namespace

Section wingSection(double x) {
    x = std::clamp(std::abs(x), 0., span * .5);
    V3 a = plan(x);
    double t = x / (span * .5);
    // Match the projected area after joining the root across the body.
    constexpr double chordScale = .9576;
    double mid = (a.x + a.y) * .5;
    return {std::lerp(mid, a.x, chordScale), std::lerp(mid, a.y, chordScale), a.z,
            std::lerp(.155, .096, t),        std::lerp(.018, .009, t),        rad(2.5 - 2 * t * t)};
}

void Builder::wings() {
    size_t start = vertices.size();
    for (double side : {-1., 1.}) {
        mainPanel(*this, side);
        // Fillet the trailing root into the narrowing fuselage.
        patch(
            wing, 36, 16,
            [&](double u, double v) {
                double x = .375 + .8 * v;
                auto section = wingSection(x);
                section.trailing -= 1.4 * std::pow(1. - v, 2.4);
                section.leading -= .42 * (1. - v);
                section.thickness += .021 * (1. - v);
                return section.point(side * x, u);
            },
            side > 0);
    }
    for (size_t i = start; i < vertices.size(); i++) {
        auto &v = vertices[i];
        auto section = wingSection(v.point.x);
        v.param.x = float(section.leading - v.point.y);
        v.param.y = float(v.point.y - section.trailing);
    }
}
} // namespace fly::wyvern
