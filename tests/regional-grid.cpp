// Numerical holdout on adapted DTM 10 data ©Kartverket, CC BY 4.0.
// The olden file is read only. See assets/SOURCES.md.
#include "../tools/regional-grid.hpp"
#include <array>
#include <cstdio>

namespace {
using namespace regional;

// Independently solve the normal-height equation, then project onto the basis.
double residual(Location origin, double east, double north) {
    Tangent map(origin);
    auto p = map(east, north);
    double theta = (p.lon - origin.lon) / degrees;
    double s = std::sin(p.lat / degrees), c = std::cos(p.lat / degrees);
    double r = Tangent::a / std::sqrt(1. - Tangent::e2 * s * s);
    auto project = [&](double h) {
        double x = (r + h) * c * std::cos(theta) - map.r * map.c;
        double y = (r + h) * c * std::sin(theta);
        double z = (r * (1. - Tangent::e2) + h) * s - map.r * (1. - Tangent::e2) * map.s;
        return std::array{y, map.c * z - map.s * x, map.s * z + map.c * x};
    };
    auto q = project(0.);
    auto w = project(-q[2] / (map.c * c * std::cos(theta) + map.s * s));
    return std::hypot(w[0] - east, w[1] - north, w[2]);
}

bool holdout() {
    auto all = fly::loadHeights("assets/olden.efh");
    // Sample one point every 30 m, predict the eight omitted 10 m points.
    constexpr int n = 385;
    Survey coarse(n, n);
    auto height = [&](int x, int y) {
        return fly::altitude(all[size_t(gridSide) * (y + 1450) + (x + 1450)]);
    };
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            coarse.z[j * n + i] = float(height(i * 3, j * 3));
        }
    }
    int count = 0;
    double linear = 0, cubic = 0, excess = 0, step = 0;
    for (int j = 1; j < n - 2; ++j) {
        for (int i = 1; i < n - 2; ++i) {
            auto z = coarse.z.data() + j * n + i;
            auto lo = std::min({z[0], z[1], z[n], z[n + 1]});
            auto hi = std::max({z[0], z[1], z[n], z[n + 1]});
            for (int k = 1; k < 9; ++k) {
                double u = (k % 3) / 3., v = (k / 3) / 3.;
                double a = std::lerp(std::lerp(z[0], z[1], u), std::lerp(z[n], z[n + 1], u), v);
                double b = sample(z, n, u, v);
                double ref = height(i * 3 + k % 3, j * 3 + k / 3);
                linear += (a - ref) * (a - ref);
                cubic += (b - ref) * (b - ref);
                excess = std::max({excess, lo - b, b - hi});
                ++count;
            }
        }
    }
    for (int i = 0; i <= 100; ++i) {
        double t = i * .01;
        step = std::max({step, std::abs(hermite(-80, 10, 10, 35, t) - 10),
                         std::abs(hermite(5, 15, 25, 35, t) - (15 + 10 * t))});
    }
    std::printf("©Kartverket 30→10 m · %d held out · bilinear %.5f, cubic %.5f m RMS · "
                "range excess %.3g m · flat/ramp error %.3g m\n",
                count, std::sqrt(linear / count), std::sqrt(cubic / count), excess, step);
    return excess < 1.e-9 && step < 1.e-9 && cubic < linear;
}
} // namespace

int main() {
    double error = 0, metric = 0;

    // Independent checks with pyproj 3.8.0, always_xy=True.
    struct Reference {
        Location p;
        int zone;
        double e, n;
    };

    for (auto [centre, zone, e, n] :
         {Reference{{57.570, -6.352}, 29, 658369.091209, 6383928.319069},
          Reference{{-24.7, 15.4}, 33, 540461.555988, 7268211.138690},
          Reference{{38.35, -109.9}, 12, 596117.625679, 4245221.925407},
          Reference{{64., -19.}, 27, 597812.110083, 7098548.748859}}) {
        auto q = utm(centre, zone);
        metric = std::max(metric, std::hypot(q.e - e, q.n - n));
        for (int i = -8; i <= 8; ++i) {
            for (int j = -8; j <= 8; ++j) {
                error = std::max(error, residual(centre, i * 2560., j * 2560.));
            }
        }
    }
    IsN93 survey;
    for (auto [centre, zone, e, n] :
         {Reference{{64.091, -17.205}, 3057, 587538.427751, 399906.778634},
          Reference{{63.91, -17.53}, 3057, 572161.202362, 379324.197449},
          Reference{{64.25, -16.88}, 3057, 602788.194750, 418113.234163},
          Reference{{64.15, -17.55}, 3057, 570565.941510, 406050.699892}}) {
        auto q = survey(centre);
        metric = std::max(metric, std::hypot(q.e - e, q.n - n));
    }
    std::printf("WGS84 projection · maximum round-trip %.3g m, UTM/Lambert residual %.3g m\n",
                error, metric);
    return error < 1.e-5 && metric < 1.e-5 && holdout() ? 0 : 1;
}
