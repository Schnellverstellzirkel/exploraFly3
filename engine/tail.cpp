#include "hinges.hpp"

namespace fly::wyvern {
namespace {
// The horizontal tail has a swept leading edge, strong dihedral and
// compact rounded tips. Two small outboard fins also extend below it.
const Loft<9> horizontal({{{0, {-4.992, -7.10, .137}},
                           {.25, {-5.010, -7.088, .175}},
                           {1.45, {-5.330, -7.012, .381}},
                           {2.20, {-5.545, -6.885, .526}},
                           {2.68, {-5.673, -6.736, .606}},
                           {2.89, {-5.738, -6.596, .641}},
                           {3.01, {-5.872, -6.416, .662}},
                           {3.056, {-6.009, -6.289, .665}},
                           {3.063, {-6.128, -6.13, .669}}}});
const Loft<13> vertical({{{.04, {-3.656, -7.082, .112}},
                          {.36, {-3.912, -7.09, .12}},
                          {.709, {-4.118, -7.127, .116}},
                          {.80, {-4.380, -7.126, .113}},
                          {1.02, {-4.628, -7.098, .110}},
                          {1.45, {-4.812, -7.002, .108}},
                          {2.1152, {-5.053, -6.805, .102}},
                          {2.6731, {-5.277, -6.568, .098}},
                          {2.9735, {-5.392, -6.359, .095}},
                          {3.1710, {-5.567, -6.145, .093}},
                          {3.2525, {-5.711, -5.985, .090}},
                          {3.2675, {-5.768, -5.932, .088}},
                          {finTip, {-5.853, -5.854, .084}}}});
const Loft<6> auxiliary({{{-.51, {-5.924, -6.368, .055}},
                          {-.42, {-5.90, -6.368, .056}},
                          {.13, {-5.761, -6.386, .06}},
                          {.58, {-5.855, -6.384, .061}},
                          {.696, {-5.96, -6.37, .063}},
                          {.716, {-6.177, -6.18, .06}}}});
} // namespace

V3 horizontalTail(double x) {
    return horizontal(std::abs(x));
}

V3 verticalTail(double z) {
    return vertical(z);
}

void Builder::empennage() {
    size_t start = vertices.size();
    verticalFin(*this);
    for (double side : {-1., 1.}) {
        stabilizer(*this, side);
        patch(finlet, 24, 16, [&](double u, double v) {
            double z = auxiliary.position(v);
            V3 d = auxiliary(z);
            Profile shape(u, d.z, 0, 0);
            return V3{side * (2.18 - .17 * z) + (d.x - d.y) * shape.height,
                      std::lerp(d.x, d.y, shape.fraction), .52 + z};
        });
    }
    // Chordwise distance is stable across the split elevator seam.
    for (size_t i = start; i < vertices.size(); ++i) {
        auto &v = vertices[i];
        if (v.point.w == float(tailplane)) {
            v.param.x = float(horizontalTail(v.point.x).x - v.point.y);
        }
    }
}
} // namespace fly::wyvern
