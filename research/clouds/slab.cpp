// Validation only. Compare a nonabsorbing, plane-parallel two-stream
// closure with photon walks. The renderer does no Monte Carlo work.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <chrono>
#include "clouds.hpp"

namespace {
constexpr double g = .862, pi = 3.141592653589793238;
std::mt19937 stochastic(2579621);

double uniform() {
    return (stochastic() + .5) / 4294967296.;
}

double slab(double depth, double incidence, int samples) {
    int transmitted = 0;
    for (int i = 0; i < samples; i++) {
        // A constant sky has cosine-weighted flux across the slab top.
        double mu = incidence > 0. ? incidence : std::sqrt(uniform());
        double z = 0.;
        while (true) {
            z -= mu * std::log(uniform());
            if (z < 0. || z > depth) {
                transmitted += z > depth;
                break;
            }
            double q = (1. - g * g) / ((1. - g) + 2. * g * uniform());
            double c = (1. + g * g - q * q) / (2. * g);
            double s = std::sqrt(std::max(0., (1. - c * c) * (1. - mu * mu)));
            mu = std::clamp(mu * c + s * std::cos(2. * pi * uniform()), -1., 1.);
        }
    }
    return double(transmitted) / samples;
}
} // namespace

int main(int argc, char **argv) {
    int samples = argc > 1 ? std::atoi(argv[1]) : 16384;
    if (samples < 1 || samples > 10000000) {
        return 1;
    }
    double mae[4]{}, peak[4]{};
    fly::CloudSlab table;
    auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 10; ++i) {
        table.build();
    }
    double cost =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
            .count() /
        10.;
    printf("CloudSlab table build %.3f ms\n", cost);
    int cases = 0;
    std::puts("tau   mu    HG    isotropic mean   two-stream    delta-Eddington   doubling");
    for (double tau : {.1, .5, 1., 2., 4., 8., 16., 32.}) {
        for (double mu : {0., .1, .25, .5, .75, 1.}) {
            double reference = slab(tau, mu, samples);
            double diffuse = 1. / (1. + .75 * (1. - g) * tau);
            double c = 1. / (1. + .5 * (1. - g) * tau);
            double attenuation = mu > 0. ? 1. - std::exp(-(1. - g * g) * tau / mu) : 0.;
            double delta = diffuse * (1. + (.75 * mu - .5) * attenuation);
            auto response = table.sample(mu, (std::log2(tau) + 12.) / 18.);
            double doubling = mu > 0. ? response.x : response.y;
            double estimate[]{diffuse, c, delta, doubling};
            printf("%4.1f %.2f %.5f  %.5f  %.5f  %.5f  %.5f\n", tau, mu, reference, diffuse, c,
                   delta, doubling);
            for (int i = 0; i < 4; i++) {
                double d = std::abs(estimate[i] - reference);
                mae[i] += d;
                peak[i] = std::max(peak[i], d);
            }
            ++cases;
        }
    }
    for (int i = 0; i < 4; i++) {
        printf("%d · %d × %d photons · MAE %.5f max %.5f\n", i, cases, samples, mae[i] / cases,
               peak[i]);
    }
}
