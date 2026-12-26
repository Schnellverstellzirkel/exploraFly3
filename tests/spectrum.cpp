#include "spectrum.hpp"
#include <cstdio>
using namespace fly;
using namespace fly::water;

int main() {
    Spectrum sea;
    sea.build({0., 18000.});
    if (sea.modes.size() != size_t(bands * plane) || sea.density(1.) != 0. || sea.peak() != 0.) {
        return 4;
    }
    for (auto m : sea.modes) {
        if (m.x != 0. || m.y != 0. || m.z != 0. || m.w != 0.) {
            return 4;
        }
    }
    for (auto m : sea.energy) {
        if (m.variance != 0. || m.slope2 != 0.) {
            return 4;
        }
    }
    for (double speed : {3.5, 4.8, 7.}) {
        sea.build({speed, 18000.});
        double ref = 0, refSlope = 0, energy = 0, slope = 0, sampled = 0;
        constexpr int n = 100000;
        double cap = 52. * 2 * pi / lengthScale.back();
        for (int i = 0; i < n; ++i) {
            double k = cap * (i + .5) * (i + .5) / (double(n) * n);
            double dk = 2. * cap * (i + .5) / (double(n) * n);
            double p = sea.density(k) * dk;
            ref += p;
            refSlope += p * k * k;
        }
        for (auto m : sea.energy) {
            energy += m.variance;
            slope += m.slope2;
        }
        std::array<double, bands> lag{}, weight{};
        double error = 0.;
        for (int i = 0; i < bands * plane; ++i) {
            auto m = sea.modes[i];
            sampled += 2. * (double(m.x) * m.x + double(m.y) * m.y);
            if (m.z != std::floor(m.z) || m.w != std::floor(m.w) || m.w >= 65536.f) {
                return 1;
            }
            if (m.x == 0.f && m.y == 0.f) {
                continue;
            }
            int b = i / plane;
            double k = 2. * pi / lengthScale[b] *
                       std::hypot(sea.signedIndex(i % N), sea.signedIndex(i / N % N));
            double expected = std::sqrt(gravity * k + .000074 * k * k * k) / (2. * pi);
            error = std::max(error, std::abs(sea.frequency(m) - expected));
            double power = double(m.x) * m.x + double(m.y) * m.y;
            lag[b] += power * std::cos(2. * pi * 240. * sea.frequency(m));
            weight[b] += power;
        }
        printf("wind %.1f m/s · significant height %.3f m · RMS slope %.4f · energy err %+.4f%% · "
               "slope err %+.4f%%\n",
               speed, 4 * std::sqrt(energy), std::sqrt(slope), 100 * (energy / ref - 1),
               100 * (slope / refSlope - 1));
        double recurrence = 0.;
        for (int b = 0; b < bands; ++b) {
            recurrence = std::max(recurrence, std::abs(lag[b] / weight[b]));
        }
        std::printf("Dispersion peak error %.5g Hz, max |240 s correlation| %.5f\n", error,
                    recurrence);
        // Verify Donelan-Banner + Horvath frequency-dependent narrowing:
        // long swell (band 0) must be substantially more directionally
        // collimated than capillary ripples (band 3).
        double swellFocus = sea.energy[0].east2 / sea.energy[0].slope2;
        double capillaryFocus = sea.energy[bands - 1].east2 / sea.energy[bands - 1].slope2;
        if (!(error <= 0x1.0001p-33 && recurrence < .5 && std::abs(sampled / energy - 1) < 1e-6 &&
              std::abs(energy / ref - 1) < .0001 && std::abs(slope / refSlope - 1) < .0001 &&
              swellFocus > capillaryFocus + .08)) {
            return 2;
        }
    }
    // The local phase must survive a lattice-edge crossing with the
    // eye on either side of the origin and distant chart coordinates.
    for (Point eye :
         {Point{}, Point{112369.3765, -95789.2345, 12.}, Point{-155001.41, 91981.07, 30.}}) {
        std::array<F4, bands> q;
        water::phase(q, eye);
        for (int i = 0; i < bands; i++) {
            auto a = q[i];
            double y = double(a.y) + a.w, x = double(a.x) + a.z;
            double z = lengthScale[i] * patchSpan;
            V3 local{z * (x + .5 * y), z * (.5 * std::sqrt(3.) * y), 0.};
            double c = std::cos(rotation[i]), s = std::sin(rotation[i]);
            if (std::hypot(local.x * c - local.y * s - eye.x, local.x * s + local.y * c - eye.y) >
                2.e-5) {
                return 5;
            }
        }
    }
    return 0;
}
