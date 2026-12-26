#include "framing.hpp"
#include <cstdio>

using namespace fly;
using namespace fly::wyvern;

namespace {
void central() {
    // Reconstruct the untrimmed centre surface before the bow relocation.
    auto old = [](double u, double v) {
        double t = .5 + .185 * u;
        auto p = hoodPoint(t, .394 - .108 * std::sin(pi * t));
        return p + (frontPane(u, 1) - p) * v;
    };
    double sy = 0, sz = 0, syy = 0, syz = 0, count = 0;
    for (int i = -50; i <= 50; i++) {
        for (int j = 0; j <= 50; j++) {
            auto p = old(.02 * i, .02 * j);
            sy += p.y;
            sz += p.z;
            syy += p.y * p.y;
            syz += p.y * p.z;
            count++;
        }
    }
    double m = (count * syz - sy * sz) / (count * syy - sy * sy), intercept = (sz - m * sy) / count;
    double rms = 0, maxd = 0, maxa = 0, dotavg = 0;
    for (int i = -50; i <= 50; i++) {
        for (int j = 0; j <= 50; j++) {
            auto f = [&](int di, int dj) {
                return old(.02 * std::clamp(i + di, -50, 50), .02 * std::clamp(j + dj, 0, 50));
            };
            auto p = f(0, 0);
            auto n = unit(cross(f(1, 0) - f(-1, 0), f(0, 1) - f(0, -1)));
            double d = (m * p.y + intercept - p.z) / std::sqrt(1. + m * m);
            rms += d * d;
            maxd = std::max(maxd, std::abs(d));
            double a = std::acos(dot(n, unit(V3{0, -m, 1})));
            maxa = std::max(maxa, a);
            dotavg += a;
        }
    }
    printf("z=%.6f*y%+.6f: RMS %.4f mm max %.4f mm; n avg %.3f° max %.3f°\n", m, intercept,
           1000 * std::sqrt(rms / count), 1000 * maxd, deg(dotavg / count), deg(maxa));
}

// Reconstruct both candidates using only boundary data. At e=1 this is
// the ruled pane with a correction along the lower rail. At e=2 the bow
// departure from its chord decays quadratically at the apex.
V3 sample(double t, double v, int e) {
    static const double start = []() {
        double a = .5, b = 1.;
        for (int i = 0; i < 36; ++i) {
            double u = (a + b) * .5;
            auto p = arch(u);
            if (p.z > hoodLip(p.y)) {
                a = u;
            } else {
                b = u;
            }
        }
        return .5 * (a + b);
    }();
    V3 p = arch(start);
    V3 a = arch(std::lerp(start, .685, t));
    V3 b = railPoint(std::lerp(p.y, frontPane(1, 1).y, v)) +
           (p - railPoint(p.y)) * ((1 - v) * (1 - v));
    V3 c = frontPane(1, v);
    V3 chord = p * (1 - t) + frontPane(1, 0) * t;
    return b * (1 - t) + c * t + (a - chord) * std::pow(1. - v, e);
}

V3 normal(double t, double v, int e) {
    constexpr double h = 1.e-5;
    V3 dt = sample(std::min(1., t + h), v, e) - sample(std::max(0., t - h), v, e);
    V3 dv = sample(t, std::min(1., v + h), e) - sample(t, std::max(0., v - h), e);
    return unit(cross(dv, dt) / (h * h));
}

double angle(V3 a, V3 b) {
    return deg(std::atan2(fly::length(cross(a, b)), dot(a, b)));
}

double spread(double v, int e) {
    std::array<V3, 65> row;
    double degrees = 0;
    for (unsigned i = 0; i < row.size(); i++) {
        row[i] = normal(double(i) / (row.size() - 1), v, e);
        for (unsigned j = 0; j < i; j++) {
            degrees = std::max(degrees, angle(row[i], row[j]));
        }
    }
    return degrees;
}

bool quarter() {
    double maxMove = 0, boundary = 0, facing = 1;
    for (int row = 0; row <= 100; ++row) {
        double v = row * .01;
        for (int col = 0; col <= 100; ++col) {
            double t = col * .01;
            double offset = fly::length(sample(t, v, 1) - sample(t, v, 2));
            if (!row || !col || row == 100 || col == 100) {
                boundary = std::max(boundary, offset);
            }
            maxMove = std::max(maxMove, offset);
            if (row < 100) {
                facing = std::min(facing, dot(normal(t, v, 1), normal(t, v, 2)));
            }
        }
    }
    printf("max movement %.3f mm boundary %.3g mm, min old/new normal dot %.5f\n", maxMove * 1000,
           boundary * 1000, facing);
    for (double v : {.5, .9, .99, .999, .9999}) {
        printf("v = %.4f, max pairwise normal change %.4f -> %.4f deg\n", v, spread(v, 1),
               spread(v, 2));
    }
    return boundary < 1.e-9 && facing > 0 && spread(.999, 2) < 1.;
}
} // namespace

int main() {
    central();
    return quarter() ? 0 : 1;
}
