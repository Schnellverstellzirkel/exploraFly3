#include "air.hpp"
#include <cstdio>
#include <chrono>
using namespace fly;
using namespace fly::air;

namespace {
V3 midpoint(double h, double mu, int n) {
    double r = radius + h, delta = toSpace(h, mu) / n;
    V3 tau{};
    for (int i = 0; i < n; ++i) {
        double d = (i + .5) * delta;
        tau += extinction(std::sqrt(r * r + d * (d + 2 * r * mu)) - radius);
    }
    return expMinus(tau * delta);
}

double err(V3 x) {
    return std::max({std::abs(x.x), std::abs(x.y), std::abs(x.z)});
}
} // namespace

int main() {
    using namespace std::chrono;
    Sun lut;
    auto start = steady_clock::now();
    lut.build();
    double ms = duration<double, std::milli>(steady_clock::now() - start).count();
    double old = 0, newError = 0, filtered = 0;
    for (int y = 0; y <= 36; ++y) {
        double h = top * y * y / (36. * 36.);
        for (int x = 0; x <= 96; x++) {
            double mu = horizon(h) + (1 - horizon(h)) * x * x / (96. * 96.);
            mu = std::clamp(mu, horizon(h), 1.);
            auto ref = midpoint(h, mu, 4096);
            old = std::max(old, err(midpoint(h, mu, 40) - ref));
            newError = std::max(newError, err(transmission(h, mu) - ref));
            filtered = std::max(filtered, err(lut.atHeight(h, mu) - ref));
        }
    }
    V3 zenithT = lut.atHeight(0, 1);
    auto expected =
        expMinus(rayleigh * (8 * (1 - std::exp(-top / 8))) + ozone * 15 + white * (mieLoss * 1.2));
    printf(
        "Sun LUT %.2f ms · 40-step max %.8g, split %.8g, bilinear %.8g · zenith %.4f, %.4f, %.4f\n",
        ms, old, newError, filtered, zenithT.x, zenithT.y, zenithT.z);
    if (norm2(lut.atHeight(2, horizon(2) - 1e-8)) != 0 || err(zenithT - expected) > 1e-6) {
        return 1;
    }
    return newError < 1e-5 && filtered < .005 ? 0 : 2;
}
