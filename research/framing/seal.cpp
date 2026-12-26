#include "framing.hpp"

#include <cstdio>

using namespace fly;
using namespace fly::wyvern;

namespace {
using Triangle = std::array<V3, 3>;

bool covered(V3 origin, V3 ray, const Triangle &t) {
    V3 e = t[1] - t[0], f = t[2] - t[0], g = origin - t[0];
    V3 h = cross(ray, f), k = cross(g, e);
    double det = dot(e, h);
    if (std::abs(det) < 1.e-13) {
        return false;
    }
    double u = dot(g, h) / det, v = dot(ray, k) / det, d = dot(f, k) / det;
    return u >= -1.e-6 && v >= -1.e-6 && u + v <= 1.000001 && d > .75 && d < 1.25;
}

V3 moving(double t) {
    return hoodPoint(t, arch(t).y - .051);
}

// Isolate the three sweeps to separate seal shape from scene lighting.
Builder sweeps(bool contour) {
    Builder b;
    b.sweep(rail, curve<56>(arch), north, .017, .031, 16, true);
    if (contour) {
        b.sweep(dark, curve<56>([](double t) { return hoodPoint(t, arch(t).y - .032); }), north,
                .015, .011, 12, true);
    } else {
        b.sweep(dark, curve<56>([](double t) { return arch(t) - north * .032; }), north, .014, .006,
                12, true);
    }
    b.sweep(paint, curve<56>(moving), north, .013, .014, 12, true);
    return b;
}

int survey(const char *label, const Builder &b) {
    int gaps = 0, rays = 0;
    std::vector<Triangle> nearby;
    nearby.reserve(700);
    // Test between mesh stations. A working joint must block the sky
    // over the entire chord from the fixed to the sliding hoop.
    for (int i = 1; i < 55; ++i) {
        double u = (i + .5) / 56.;
        V3 fixed = arch(u), cup = moving(u);
        nearby.clear();
        for (size_t k = 0; k < b.indices.size(); k += 3) {
            const auto &a = b.vertices[b.indices[k]];
            if (int(a.point.w) != dark && int(a.point.w) != paint && int(a.point.w) != rail) {
                continue;
            }
            if (norm2(a.point.xyz() - fixed) > .12 * .12) {
                continue;
            }
            nearby.push_back({a.point.xyz(), b.vertices[b.indices[k + 1]].point.xyz(),
                              b.vertices[b.indices[k + 2]].point.xyz()});
        }
        for (int j = 1; j < 16; ++j) {
            V3 target = fixed + (cup - fixed) * (j / 16.);
            for (V3 o : {eye, eye + east * .05, eye - east * .05, eye + zenith * .03,
                         eye - zenith * .03}) {
                if (std::none_of(nearby.begin(), nearby.end(), [&](const Triangle &tri) {
                        return covered(o, target - o, tri);
                    })) {
                    ++gaps;
                }
                ++rays;
            }
        }
    }
    printf("%s %d uncovered rays / %d\n", label, gaps, rays);
    return gaps;
}
} // namespace

int main() {
    survey("translated seal", sweeps(false));
    int trial = survey("contour seal", sweeps(true));
    Builder b;
    b.fuselage();
    survey("installed assembly", b);
    return trial != 0;
}
