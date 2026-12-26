#include "contact.cull.hpp"
#include <cstdio>

using namespace fly;

namespace {
double sample() {
    static uint32_t seed = 8911397u;
    seed = 1664525u * seed + 1013904223u;
    return (seed + .5) / 4294967296.;
}

V3 draw() {
    return {2. * sample() - 1., 2. * sample() - 1., 2. * sample() - 1.};
}

double level() {
    return sample() * 4096. - 128.;
}

bool faces() {
    using namespace contact;
    int under = 0, loose = 0;
    double gap = 0.;
    constexpr int count = 65536;
    for (int k = 0; k < count; ++k) {
        Cell c{level(), level(), level(), level()};
        double x = spacing * int(60000 * sample()), y = spacing * int(60000 * sample());
        V3 p{x + spacing * sample(), y + spacing * sample(), 0.};
        Bounds piece = Bounds::sweep(p, p + draw() * 3., k % 8 ? sample() : 0.);
        double bound = ceiling(c, piece, x, y);
        double x0 = std::max(0., piece.low.x - x), x1 = std::min(spacing, piece.high.x - x);
        double y0 = std::max(0., piece.low.y - y), y1 = std::min(spacing, piece.high.y - y);
        double highest = -1.e6;
        auto check = [&](double u, double v) {
            double a = std::min(u, v), b = std::max(u, v);
            double z =
                (c.sw * (spacing - b) + (u > v ? c.se : c.nw) * (b - a) + c.ne * a) / spacing;
            highest = std::max(highest, z);
        };
        // Include all rectangle corners and all four intersections with
        // the diagonal, with no a priori choice of active terrain face.
        for (double u : {x0, x1}) {
            if (u >= y0 && u <= y1) {
                check(u, u);
            }
            for (double v : {y0, y1}) {
                if (v >= x0 && v <= x1) {
                    check(v, v);
                }
                check(u, v);
            }
        }
        for (int i = 0; i < 16; ++i) {
            check(std::lerp(x0, x1, sample()), std::lerp(y0, y1, sample()));
        }
        under += bound < highest;
        loose += bound - highest > 2. * cushion;
        gap = std::max(gap, bound - highest);
    }
    std::printf(
        "Terrain rectangles · %d tests · %d underestimates · %d loose · max surplus %.3g m\n",
        count, under, loose, gap);
    return !under && !loose;
}

bool windows() {
    using namespace contact;
    int excluded = 0, clipped = 0;
    double sum = 0.;
    constexpr int count = 262144;
    for (int k = 0; k < count; ++k) {
        V3 origin{150000 * sample(), 150000 * sample(), level()};
        V3 travel = draw() * (k % 2 ? 25. : 4.);
        double t = k % 16 == 0 ? 0. : k % 16 == 1 ? 1. : sample();
        double error = k % 4 ? sample() * .1 : 0.;
        Window bounds;
        V3 point{};
        double total = 0.;
        // Points inside the deformed shape are convex combinations of
        // vertices, each contained within an expanded motion chord.
        for (int i = 0; i < 3; ++i) {
            V3 a = origin + draw() * 6.;
            V3 b = a + travel + draw() * .2;
            bounds.a.include(a);
            bounds.b.include(b);
            double weight = k % 5 ? sample() : (i == 0 ? 1. : 0.);
            total += weight;
            auto shift = k % 7 ? draw() : V3{1., -1., -1.};
            point += (a + (b - a) * t + shift * error) * weight;
        }
        point = point / total;
        double x = point.x - spacing * (k % 6 ? sample() : 0.);
        double y = point.y - spacing * (k % 9 ? sample() : 1.);
        double z = point.z + (k % 4 ? sample() : 0.);
        Interval span;
        span.high = k % 2 ? 1. : t;
        bool active = bounds.clip(span, x, y, z, error + cushion);
        excluded += !active || span.low > t || span.high < t;
        clipped += span.low > 0. || span.high < (k % 2 ? 1. : t);
        sum += span.high - span.low;
    }
    std::printf("Windows · %d planted · %d excluded · %d tightened · mean remaining %.5f\n", count,
                excluded, clipped, sum / count);
    return !excluded;
}
} // namespace

int main() {
    return !(faces() && windows());
}
