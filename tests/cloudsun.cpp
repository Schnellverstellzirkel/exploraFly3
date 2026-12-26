#include "clouds.hpp"
#include "sky.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>

using namespace fly;

int main() {
    Sky sky;
    sky.sun.build();
    sky.scatter.build(sky.sun);
    sky.irradiance.build(sky.sun, sky.scatter);
    Weather w;
    constexpr V3 tint{1., .982, .965};
    constexpr double green =
        (air::rayleigh.y - air::rayleigh.x) / (air::rayleigh.z - air::rayleigh.x);
    double avg[4]{}, peak[4]{};
    int count = 0;
    for (double deg : {1., 3., 7., 13., 25., 49., 75., 90.}) {
        V3 sun = orientation(rad(245.), rad(deg)).forward;
        for (double base : {.7, 1.3, 2.28, 3.8, 5.1}) {
            w.base = base * 1000.;
            F4 beam, diffuse;
            w.lighting(sky, sun, beam, diffuse);
            V3 slope{beam.w, std::lerp(double(beam.w), double(diffuse.w), green), diffuse.w};
            for (int i = 0; i <= 64; i++) {
                double f = (i - 32.) / 32., h = base + 1.024 * (f + 1.);
                V3 exact = hadamard(sky.sun.atHeight(h, sun.z), tint);
                V3 skyExact = hadamard(sky.irradiance.atHeight(h, sun.z), tint);
                V3 beam1 = hadamard(beam.xyz(), V3{1., 1., 1.} + slope * f);
                V3 sky1 = diffuse.xyz() * (1. - f * (1.024 / 8.));
                V3 errors[] = {beam.xyz() - exact, beam1 - exact, diffuse.xyz() - skyExact,
                               sky1 - skyExact};
                for (int j = 0; j < 4; j++) {
                    auto e = errors[j];
                    avg[j] += (std::abs(e.x) + std::abs(e.y) + std::abs(e.z)) / 3.;
                    peak[j] = std::max({peak[j], std::abs(e.x), std::abs(e.y), std::abs(e.z)});
                }
                count++;
            }
        }
    }
    printf("Cloud altitude %d probes · beam MAE %.6f→%.6f peak %.6f→%.6f · diffuse MAE %.6f→%.6f "
           "peak %.6f→%.6f\n",
           count, avg[0] / count, avg[1] / count, peak[0], peak[1], avg[2] / count, avg[3] / count,
           peak[2], peak[3]);
    w.cover = 0.;
    F4 beam{1, 1, 1, 1}, diffuse{1, 1, 1, 1};
    w.lighting(sky, {0, 0, 1}, beam, diffuse);
    if (norm2(beam.xyz()) + norm2(diffuse.xyz()) != 0. || beam.w || diffuse.w) {
        return 2;
    }
    return !std::isfinite(avg[1] + avg[3]) || avg[1] >= avg[0] || avg[3] >= avg[2];
}
