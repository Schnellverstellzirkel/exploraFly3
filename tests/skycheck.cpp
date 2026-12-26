// Independent full-azimuth flux integral for the CPU observer table.
// No imagery, display profile, or hand-picked colors enter the test.
#include "sky.hpp"
#include <chrono>
#include <cstdio>

using namespace fly;
using namespace fly::air;

namespace {
// Equal projected area on the solar disc. Compare against geometric
// occultation and the transmitted beam independently of the 1D quadrature.
bool checkDisc(const Sun &sun) {
    constexpr int radial = 32, angles = 96;
    double peak = 0, visible = 0;
    for (double h : {.00001, 1., 12., 50.}) {
        double limit = horizon(h);
        for (int i = -10; i <= 20; ++i) {
            double mu = std::sin(std::asin(limit) + solarRadius * i / 8.);
            auto estimate = finiteSun(sun, h, mu);
            V3 flux{};
            int clear = 0;
            for (int j = 0; j < radial; ++j) {
                double r = std::sin(solarRadius) * std::sqrt((j + .5) / radial);
                double center = mu * std::sqrt(1 - r * r);
                double height = r * std::sqrt(1 - mu * mu);
                for (int k = 0; k < angles; ++k) {
                    double z = center + height * std::cos(pi * (k + .5) / angles);
                    flux += sun.atHeight(h, z);
                    clear += z >= limit;
                }
            }
            double error = length(flux / (radial * angles) - estimate.normal);
            double mask = std::abs(double(clear) / (radial * angles) - estimate.visible);
            if (!std::isfinite(error + mask)) return false;
            peak = std::max(peak, error);
            visible = std::max(visible, mask);
        }
    }
    std::printf("Solar disc · peak absolute RGB %.6f, geometric coverage %.6f\n", peak, visible);
    return peak < .0015 && visible < .005;
}

V3 hemisphere(const Sky &sky, double h, double sun) {
    constexpr int n = 36, az = 48, steps = 64;
    constexpr double g = .8;
    V3 flux{};
    double r = radius + h;
    for (int j = 0; j < n; ++j) {
        double mu = (j + .5) / n;
        double maxD = toSpace(h, mu), horizontal = std::sqrt((1 - mu * mu) * (1 - sun * sun));
        for (int k = 0; k < az; ++k) {
            double nu = mu * sun + horizontal * std::cos(pi * (k + .5) / az);
            double pR = 3 * (1 + nu * nu) / (16 * pi);
            double pM = 2 * pR * (1 - g * g) /
                        ((2 + g * g) * std::pow(1 + g * g - 2 * g * nu, 1.5));
            V3 t = white;
            double start = 0;
            for (int i = 1; i <= steps; ++i) {
                double d = maxD * i * i / (steps * steps), midpoint = .5 * (start + d);
                double height = std::sqrt(r * r + midpoint * (midpoint + 2 * r * mu)) - radius;
                double sunCos = (r * sun + midpoint * nu) / (radius + height);
                V3 ext = extinction(height), tr = expMinus(ext * (d - start));
                V3 W{(1 - tr.x) / ext.x, (1 - tr.y) / ext.y, (1 - tr.z) / ext.z};
                V3 a = rayleigh * std::exp(-height / 8.);
                V3 b = white * (mie * std::exp(-height / 1.2));
                V3 direct = hadamard(sky.sun.atHeight(height, sunCos), a * pR + b * pM);
                V3 secondary = hadamard(sky.scatter.atHeight(height, sunCos), a + b);
                flux += hadamard(hadamard(t, W), direct + secondary) * mu;
                t = hadamard(t, tr);
                start = d;
            }
        }
    }
    return flux * (2. / (n * az));
}
} // namespace

int main() {
    Sky sky;
    sky.sun.build();
    if (!checkDisc(sky.sun)) return 3;
    sky.scatter.build(sky.sun);
    auto start = std::chrono::steady_clock::now();
    sky.irradiance.build(sky.sun, sky.scatter);
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    double worst = 0., rms = 0.;
    int samples = 0;
    for (double h : {.00001, .9857964, 5., 12.}) {
        for (double elev : {-1., 2., 7., 30., 51., 88.}) {
            Camera camera{{0, 0, h * 1000}};
            Light source{orientation(rad(193.), rad(elev)).forward, 17.};
            auto frame = sky.frame(camera, 1., source);
            auto ref = hadamard(hemisphere(sky, h, source.sun.z), {1., .982, .965});
            auto err = length(ref - frame.ambient.xyz()) / length(ref);
            if (!std::isfinite(err) || frame.ambient.w != 17 || frame.direct.w > 0) return 1;
            worst = std::max(worst, err);
            rms += err * err;
            ++samples;
            if (h == .9857964 && elev == 51.) {
                auto q = frame.ambient;
                std::printf("Olden observer sky irradiance / pi %.6f %.6f %.6f, quadrature "
                            "%.6f %.6f %.6f\n", q.x, q.y, q.z, ref.x, ref.y, ref.z);
            }
        }
    }
    rms = std::sqrt(rms / samples);
    std::printf("%d skies · CPU table %.3f ms · relative RMS %.3f%%, peak %.3f%%\n", samples, ms,
                100 * rms, 100 * worst);
    return worst < .05 && rms < .02 ? 0 : 2;
}
