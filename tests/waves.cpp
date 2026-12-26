#include "waves.hpp"
#include <cstdio>
#include <stdexcept>
using namespace fly;
using namespace fly::water;

namespace {
F4 direct(const Spectrum &sea, int x, int y, int b, double seconds) {
    double h = 0, dx = 0, dy = 0, v = 0;
    for (int j = 0; j < N; j++) {
        for (int i = 0; i < N; i++) {
            auto mode = sea.modes[b * plane + j * N + i];
            double u = sea.signedIndex(i), w = sea.signedIndex(j);
            double frequency = sea.frequency(mode);
            double omega = frequency * 2 * pi;
            double phase = ((u * x + w * y) / N - std::remainder(frequency * seconds, 1.)) * 2 * pi;
            double re = mode.x * std::cos(phase) - mode.y * std::sin(phase);
            double im = mode.x * std::sin(phase) + mode.y * std::cos(phase);
            h += 2 * re;
            dx -= 2 * im * u * 2 * pi / lengthScale[b];
            dy -= 2 * im * w * 2 * pi / lengthScale[b];
            v += 2 * im * omega;
        }
    }
    return {float(h), float(dx), float(dy), float(v)};
}
} // namespace

int main() try {
    Gpu gpu;
    gpu.open();
    Spectrum sea;
    sea.build({});
    Waves waves;
    waves.create(gpu, sea, true);
    double maxH = 0, maxSlope = 0, maxVel = 0;
    for (double t : {-.001, 0., 17.313, 119., 239.9, 240., 3600.125, 86399.999, 86400.}) {
        auto cmd = gpu.begin();
        waves.transform(cmd, t, true);
        gpu.finish(cmd);
        auto surface = static_cast<F4 *>(waves.surface.ptr);
        for (int b = 0; b < bands; b++) {
            double mean = 0;
            for (int i = 0; i < plane; i++) {
                auto a = surface[b * plane + i];
                if (!std::isfinite(a.x + a.y + a.z + a.w)) {
                    return 1;
                }
                mean += a.x / plane;
            }
            if (std::abs(mean) > 1e-5) {
                return 2;
            }
            for (int k = 0; k < 8; k++) {
                int x = (53 * k) % N, y = (41 * k) % N;
                auto a = surface[b * plane + y * N + x], d = direct(sea, x, y, b, t);
                maxH = std::max(maxH, std::abs(double(a.x - d.x)));
                maxSlope =
                    std::max({maxSlope, std::abs(double(a.y - d.y)), std::abs(double(a.z - d.z))});
                maxVel = std::max(maxVel, std::abs(double(a.w - d.w)));
            }
        }
    }
    printf("2D IFFT vs direct · max height %.7g m, slope %.7g, speed %.7g m/s\n", maxH, maxSlope,
           maxVel);
    return maxH < .0001 && maxSlope < .0004 && maxVel < .0004 ? 0 : 3;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
