#include "medium.hpp"
#include <chrono>
#include <cstdio>
#include <memory>
#include <stdexcept>
using namespace skycheck;
using Time = std::chrono::steady_clock;

namespace {
double ms(Time::time_point t) {
    return std::chrono::duration<double, std::milli>(Time::now() - t).count();
}

template <typename Grid> double maxError(const Grid &a, const Grid &b) {
    double worst = 0.;
    for (size_t i = 0; i < a.pixels.size(); ++i) {
        auto error = length(a.pixels[i].xyz() - b.pixels[i].xyz());
        if (!std::isfinite(error)) throw std::runtime_error("Invalid LUT");
        worst = std::max(worst, error);
    }
    return worst;
}
} // namespace

int main() try {
    Sun oldSun, sun;
    Scatter oldJ, j;
    oldSun.build();
    oldJ.build(oldSun);
    setup(sun, j, clear);
    double dT = maxError(oldSun, sun), dJ = maxError(oldJ, j);
    std::printf("Baseline agreement max |ΔRGB| direct %.8g, indirect %.8g\n", dT, dJ);
    if (dT > 5.e-6 || dJ > 5.e-6) return 1;
    for (auto p : {clear, coastal}) {
        auto start = Time::now();
        solar(sun, p);
        auto mid = Time::now();
        isotropic(sun, j, p);
        double b = ms(mid), a = ms(start) - b;
        GroundSplit split;
        split.build(sun,p);
        LightGrid grid;
        double splitError = 0.;
        for (int y=0;y<j.height;y++) {
            for (double mu : grid.up) {
                double h=grid.altitude(y);
                auto got = split.atHeight(h,mu,white*p.ground);
                splitError = std::max(splitError,length(got-j.atHeight(h,mu)));
            }
        }
        std::printf("Ground split agreement %.8g\n",splitError);
        if (splitError>1.e-7) return 4;
        V3 aerosolT = p.aerosolLoss;
        std::printf("Aerosol loss %.9f %.9f %.9f, scale %.2f km, SSA %.3f, g %.3f\n",
                    aerosolT.x, aerosolT.y, aerosolT.z, p.scale, p.ssa, p.g);
        std::printf("128² solar build %.3f ms, 40×24 isotropic %.3f ms\n", a, b);
        auto dense = std::make_unique<SolarMap<512>>();
        solar(*dense, p);
        double lutErr = 0, fineErr = 0;
        for (int v = 0; v <= 128; ++v) {
            double h = top * v * v / 16384, cut = horizon(h);
            for (int u = 0; u <= 256; ++u) {
                double mu = cut + (1 - cut) * u * u / 65536;
                auto exact = direct(p, h, mu);
                lutErr = std::max(lutErr, length(sun.atHeight(h, mu) - exact));
                fineErr = std::max(fineErr, length(dense->atHeight(h, mu) - exact));
            }
        }
        V3 zen = expMinus(rayleigh * (8 * (1 - std::exp(-top / 8))) + ozone * 15 +
                          p.aerosolLoss * (p.scale * (1 - std::exp(-top / p.scale))));
        std::printf("Solar interpolation max |ΔRGB| 128² %.6g, 512² %.6g, "
                    "vertical analytic error %.6g\n", lutErr, fineErr, length(direct(p, 0, 1) - zen));
        if (fineErr > .001 || lutErr > .01 || length(direct(p, 0, 1) - zen) > 1.e-8) return 2;
    }
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 3;
}
