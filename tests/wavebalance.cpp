#include "wavebalance.hpp"
#include <chrono>
#include <cstdio>

using namespace fly;
using namespace fly::water;

namespace {
std::array<double, 4> direct(Breeze wind) {
    Spectrum s;
    s.breeze = wind;
    constexpr int n = 2048;
    double kMax = 52. * 2 * pi / lengthScale.back();
    double h = 0., g = 0., h0 = 0., g0 = 0.;
    for (int i = 0; i < n; ++i) {
        double t = (i + .5) / n;
        double k = kMax * t * t;
        double e = s.density(k) * 2 * kMax * t / n;
        double omega = std::sqrt(k * (gravity + .000074 * k * k));
        double c = omega / k, group = .5 * (gravity + 3. * .000074 * k * k) / omega;
        double inverseAge = .0305 * wind.speed / c;
        double beta = .04 * .735 * inverseAge * inverseAge * omega;
        double loss = 4. * 1.5e-6 * k * k;
        double transit = wind.fetch / group;
        auto relax = [&](double rate) { return 1. - 1. / (1. + transit * rate); };
        double net = std::max(0., beta - loss);
        double power = net / beta * relax(net) / relax(beta);
        h += e * power;
        g += k * k * e * power;
        h0 += e;
        g0 += k * k * e;
    }
    return {4. * std::sqrt(h), std::sqrt(g), 4. * std::sqrt(h0), std::sqrt(g0)};
}

std::array<double, 2> table(const WaveBalance &lut, const Spectrum &source, Breeze wind) {
    double u = wind.speed / source.breeze.speed;
    double q = u * (wind.fetch / source.breeze.fetch);
    double x =
        std::clamp(WaveBalance::coordinate(std::log2(q)), 0., double(WaveBalance::width - 1));
    int lo = std::min(int(x), WaveBalance::width - 2);
    double v =
        std::clamp(WaveBalance::speedCoordinate(std::log2(u)), 0., double(WaveBalance::speeds - 1));
    int row = std::min(int(v), WaveBalance::speeds - 2);
    double power[2]{};
    for (int r = 0; r < 2; r++) {
        for (int i = 0; i < bands; i++) {
            auto fetch = [&](int y) {
                int k = ((r * WaveBalance::speeds + y) * WaveBalance::width + lo) * bands + i;
                return std::lerp(double(lut.gains[k]), double(lut.gains[k + bands]), x - lo);
            };
            double a = std::lerp(fetch(row), fetch(row + 1), v - row);
            a *= std::min(1., u / std::exp2(WaveBalance::logVelocity(0)));
            const auto &m = source.energy[i];
            power[r] += a * a * (r ? m.slope2 : m.variance);
        }
    }
    return {4. * std::sqrt(power[0]), std::sqrt(power[1])};
}
} // namespace

int main() {
    Spectrum source;
    source.build({});
    WaveBalance lookup;
    lookup.build({0., 18000.});
    for (auto g : lookup.gains) {
        if (g != 0.) {
            return 3;
        }
    }
    auto t = std::chrono::steady_clock::now();
    lookup.build(source.breeze);
    double ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    for (auto g : lookup.gains) {
        if (!(g >= 0 && g < 20)) {
            return 1;
        }
    }
    double peak[2]{}, rms[2]{}, absolute[2]{}, peakAbsolute[2]{};
    int count = 0;
    for (int i = 0; i < 80; i++) {
        for (int j = 0; j < 40; j++) {
            Breeze wind = source.breeze;
            wind.speed = .72 * std::exp2(3.90 * i / 79.);
            wind.fetch *= std::exp2(-12. * j / 39.);
            auto exact = direct(wind);
            auto est = table(lookup, source, wind);
            for (int k = 0; k < 2; k++) {
                double error = est[k] - exact[k];
                double d = error / exact[k + 2];
                rms[k] += d * d;
                peak[k] = std::max(peak[k], std::abs(d));
                absolute[k] += error * error;
                peakAbsolute[k] = std::max(peakAbsolute[k], std::abs(error));
            }
            count++;
        }
    }
    std::printf("Wave fetch lookup %zu bytes, %.3f ms startup, %d cases. Height RMS %.3f%% peak "
                "%.3f%%, slope RMS %.3f%% peak %.3f%%\n",
                sizeof lookup, ms, count, 100 * std::sqrt(rms[0] / count), 100 * peak[0],
                100 * std::sqrt(rms[1] / count), 100 * peak[1]);
    std::printf("Absolute height RMS %.6f m, peak %.6f m. Slope RMS %.6f, peak %.6f.\n",
                std::sqrt(absolute[0] / count), peakAbsolute[0], std::sqrt(absolute[1] / count),
                peakAbsolute[1]);
    return peak[0] < .03 && peak[1] < .03 ? 0 : 2;
}
