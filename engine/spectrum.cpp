#include "spectrum.hpp"
#include <stdexcept>

namespace fly::water {
namespace {
double sq(double x) {
    return x * x;
}

double smoothstep(double edge0, double edge1, double x) {
    double t = std::clamp((x - edge0) / (edge1 - edge0), 0., 1.);
    return t * t * (3. - 2. * t);
}

// Donelan-Banner (1985) sech^2 frequency-dependent directional spreading with
// Horvath (SIGGRAPH 2015) swell collimation and a subtle coastal cross-swell
// offset below the wind-sea peak. Exact integral over [-pi, pi] equals 1.
double directionalSpread(double thetaWind, double ratio) {
    double swellMix = 1. - smoothstep(.72, 1.12, ratio);
    double theta0 = .21 * swellMix; // ~12 deg coastal swell offset from local wind
    double dtheta = std::atan2(std::sin(thetaWind - theta0), std::cos(thetaWind - theta0));
    double beta = 1.24;
    if (ratio < .95) {
        beta = 2.61 * std::pow(std::max(.56, ratio), 1.3);
    } else if (ratio < 1.6) {
        beta = 2.28 * std::pow(ratio, -1.3);
    }
    // Narrow gravity/swell wave trains into long coherent crests while keeping
    // high-wavenumber capillary ripples naturally broader.
    beta += 2.6 / (1. + sq(ratio / 1.35));
    double c = std::cosh(beta * dtheta);
    return (beta / (2. * std::tanh(beta * pi))) / (c * c);
}

double uniform01(uint32_t &s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return (s + .5) / 4294967296.;
}
} // namespace

void phase(std::array<F4, bands> &coordinates, Point eye) {
    for (int i = 0; i < bands; ++i) {
        double c = std::cos(rotation[i]), s = std::sin(rotation[i]);
        double scale = 1. / (lengthScale[i] * patchSpan);
        double y = (eye.y * c - eye.x * s) * scale * (2. / std::sqrt(3.));
        double x = (eye.x * c + eye.y * s) * scale - .5 * y;
        double a = std::floor(x), b = std::floor(y);
        coordinates[i] = {float(x - a), float(y - b), float(a), float(b)};
    }
}

// Fetch-limited JONSWAP. Return a 1-D density in wavenumber (radians/m),
// with a short-wave rolloff and continuous transitions between four bands.
double Spectrum::peak() const {
    if (breeze.speed == 0.) {
        return 0.;
    }
    return 22 * std::cbrt(gravity * gravity / (breeze.speed * breeze.fetch));
}

double Spectrum::density(double k) const {
    if (k <= 0 || breeze.speed == 0.) {
        return 0;
    }
    double a = .076 * std::pow(sq(breeze.speed) / (breeze.fetch * gravity), .22);
    double wp = peak(), w = std::sqrt(gravity * k);
    double spread = w <= wp ? .07 : .09;
    double shape = std::exp(-.5 * sq((w - wp) / (spread * wp)));
    double base =
        a * sq(gravity) * std::exp(-1.25 * sq(sq(wp / w))) * std::pow(3.3, shape) / (w * sq(sq(w)));
    // Fetch-gated open-ocean swell lobe (~27-35 m coastal swell in open sea,
    // vanishing in sheltered fjords/lakes). Depends solely on U^0.66 and U*F
    // so WaveBalance's similarity factorization remains exact.
    double uf = breeze.speed * breeze.fetch;
    double gate = smoothstep(13.965784284662087, 16.165784284662087, std::log2(std::max(1., uf)));
    if (gate > 0.) {
        double ws = .66 * wp;
        double sSpread = w <= ws ? .13 : .15;
        double sShape = std::exp(-.5 * sq((w - ws) / (sSpread * ws)));
        base += .13 * gate * a * sq(gravity) * std::exp(-1.25 * sq(sq(ws / w))) *
                std::pow(2.4, sShape) / (w * sq(sq(w)));
    }
    return base * (.5 * w / k) * std::exp(-sq(.005 * k));
}

void Spectrum::build(Breeze wind, uint32_t seed) {
    if (!(wind.speed >= 0 && wind.fetch > 0) || !seed) {
        throw std::runtime_error("Invalid wave source");
    }
    breeze = wind;
    V3 dir = unit({wind.direction.x, wind.direction.y, 0});
    modes.assign(bands * plane, F4{});
    energy = {};
    if (wind.speed == 0.) {
        return;
    }
    double wp = peak();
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
                double along = (dir.x * x + dir.y * y) / k;
                double across = (-dir.y * x + dir.x * y) / k;
                double theta = std::atan2(across, along);
                double spread = directionalSpread(theta, std::sqrt(gravity * k) / wp);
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
                auto fixed = uint64_t(std::llround(omega * (0x1p32 / (2 * pi))));
                modes[b * plane + j * N + i] = {float(r * std::cos(phase)),
                                                float(r * std::sin(phase)), float(fixed >> 16),
                                                float(fixed & 0xffffu)};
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
