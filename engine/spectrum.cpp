#include "spectrum.hpp"
#include <stdexcept>

namespace fly::water {
namespace {
double sq(double x) {
    return x * x;
}

double uniform01(uint32_t &s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return (s + .5) / 4294967296.;
}
} // namespace

// Fetch-limited JONSWAP. Return a 1-D density in wavenumber (radians/m),
// with a short-wave rolloff and continuous transitions between four bands.
double Spectrum::peak() const {
    return 22 * std::cbrt(gravity * gravity / (breeze.speed * breeze.fetch));
}

double Spectrum::density(double k) const {
    if (k <= 0) {
        return 0;
    }
    double a = .076 * std::pow(sq(breeze.speed) / (breeze.fetch * gravity), .22);
    double wp = peak(), w = std::sqrt(gravity * k);
    double spread = w <= wp ? .07 : .09;
    double shape = std::exp(-.5 * sq((w - wp) / (spread * wp)));
    double base =
        a * sq(gravity) * std::exp(-1.25 * sq(sq(wp / w))) * std::pow(3.3, shape) / (w * sq(sq(w)));
    return base * (.5 * w / k) * std::exp(-sq(.005 * k));
}

void Spectrum::build(Breeze wind, uint32_t seed) {
    if (!(wind.speed > 0 && wind.fetch > 0) || !seed) {
        throw std::runtime_error("Invalid wave source");
    }
    breeze = wind;
    V3 dir = unit({wind.direction.x, wind.direction.y, 0});
    modes.assign(bands * plane, F4{});
    energy = {};
    for (int b = 0; b < bands; b++) {
        double dk = 2 * pi / lengthScale[b], c = std::cos(rotation[b]), s = std::sin(rotation[b]);
        auto fade = [](double bin) {
            double t = std::clamp((bin - 43.) / 18., 0., 1.);
            return t * t * (3. - 2 * t);
        };
        double norm = 0;
        for (int j = 0; j < N; j++) {
            for (int i = 0; i < N; i++) {
                int u = signedIndex(i), v = signedIndex(j);
                double k = dk * std::sqrt(double(u * u + v * v));
                if (k <= 0.) {
                    continue;
                }
                double start = b ? fade(k * lengthScale[b - 1] / (2 * pi)) : 1.;
                double end = b == bands - 1 ? (k <= 52 * dk ? 1. : 0.) : 1. - fade(k / dk);
                double portion = start * end;
                if (portion <= 0.) {
                    continue;
                }
                double x = (u * c - v * s) * dk, y = (u * s + v * c) * dk;
                double cosine = std::max(0., (dir.x * x + dir.y * y) / k);
                // cos^2 over the forward half-plane plus weak diffuse swell.
                double spread = (.94 * 2 * sq(cosine) + .03) / pi;
                double power = density(k) * portion * spread * dk * dk / k;
                auto &m = energy[b];
                m.variance += power;
                m.slope2 += power * k * k;
                m.east2 += power * x * x;
                m.north2 += power * y * y;
                // Each travelling mode will also enter its conjugate partner.
                double r = std::sqrt(-.5 * power * std::log(uniform01(seed)));
                double phase = 2 * pi * uniform01(seed);
                double omega = std::sqrt(gravity * k + .000074 * k * k * k);
                double cycles = std::round(omega * loop / (2 * pi));
                modes[b * plane + j * N + i] = {float(r * std::cos(phase)),
                                                float(r * std::sin(phase)), float(cycles), 0};
                norm += 2 * r * r;
            }
        }
        // Eliminate random energy error in sparse bins without changing phases.
        double factor = std::sqrt(energy[b].variance / std::max(1e-40, norm));
        for (int i = b * plane; i < (b + 1) * plane; i++) {
            modes[i].x *= float(factor);
            modes[i].y *= float(factor);
        }
    }
}
} // namespace fly::water
