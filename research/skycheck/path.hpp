#pragma once
#include "integrate.hpp"
#include <cstdint>
#include <stdexcept>

namespace skycheck {
inline double band(V3 v, int channel) {
    return channel == 0 ? v.x : channel == 1 ? v.y : v.z;
}

struct Samples {
    // SplitMix64 produces independent reproducible streams for each test.
    uint64_t state;
    double operator()() {
        auto z = (state += UINT64_C(0x9e3779b97f4a7c15));
        z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
        z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
        z ^= z >> 31;
        return (.5 + double(z >> 12)) * 0x1p-52;
    }

    V3 around(V3 axis, double mu) {
        V3 x = unit(cross(axis, std::abs(axis.z) < .9 ? fly::zenith : fly::east));
        V3 y = cross(axis, x);
        double phi = 2 * pi * (*this)();
        return axis * mu + horizontal(mu) * (std::cos(phi) * x + std::sin(phi) * y);
    }

    // Cornette–Shanks is HG multiplied by (1+μ²), normalised.
    // g = 0 gives the Rayleigh phase exactly.
    V3 phaseDirection(V3 axis, double g) {
        double mu;
        do {
            double u = (*this)();
            if (g == 0) {
                mu = 2 * u - 1;
            } else {
                double k = (1 - g * g) / (1 - g + 2 * g * u);
                mu = std::clamp((1 + g * g - k * k) / (2 * g), -1., 1.);
            }
        } while (2 * (*this)() > 1 + mu * mu);
        return around(axis, mu);
    }
};

// Shell-wise delta tracking for one wavelength. Upper bounds are computed
// independently of the direct beam interpolation and of the view-ray march.
struct Transport {
    static constexpr int count = 4;
    static constexpr double shell[count+1]{0., 4., 14., 40., top};
    const Profile &p;
    const SolarMap<512> &solarMap;
    int channel;
    double major[count]{}, mol, aerosol, absorb;

    Transport(const Profile &profile, const SolarMap<512> &sun, int c)
        : p(profile), solarMap(sun), channel(c), mol(band(p.molecular,c)),
          aerosol(band(p.aerosolLoss,c)), absorb(band(p.absorption,c)) {
        for (int i = 0; i < count; ++i) {
            double h = shell[i];
            auto z = std::clamp(25., h, shell[i + 1]);
            major[i] = mol * std::exp(-h/8) + aerosol * std::exp(-h/p.scale) +
                       absorb * std::max(0., 1 - std::abs(z - 25) / 15.);
        }
    }

    struct Medium {
        double h, r, m, loss;
        double scatter() const { return r + m; }
    };
    Medium medium(double h) const {
        double r = mol * std::exp(-h / 8), m = aerosol * std::exp(-h / p.scale);
        double o = absorb * std::max(0., 1 - std::abs(h - 25) / 15.);
        return {h, r, p.ssa * m, r + m + o};
    }

    V3 scatter(Samples &rng, V3 d, Medium m) const {
        return rng.phaseDirection(d, rng() * m.scatter() < m.r ? 0. : p.g);
    }

    enum Event { escape, ground, volume };

    // x is signed distance along the geocentric chord from closest approach.
    Event next(Samples &rng, V3 &point, V3 d, Medium &air) const {
        double x0 = dot(point,d);
        double b2 = std::max(0., norm2(point) - x0 * x0);
        auto end = [&](double h) {
            return std::sqrt(std::max(0., (radius + h) * (radius + h) - b2));
        };
        double x = x0;
        auto segment = [&](int i, double edge) {
            if (edge <= x) return false;
            double candidate = x;
            while (true) {
                candidate -= std::log(rng()) / major[i];
                if (candidate >= edge) break;
                double h = std::max(0., std::sqrt(b2 + candidate * candidate) - radius);
                air = medium(h);
                if (air.loss > major[i] * (1 + 1.e-10)) throw std::runtime_error("Bad majorant");
                if (rng() * major[i] < air.loss) {
                    point += d * (candidate - x0);
                    return true;
                }
            }
            x = edge;
            return false;
        };

        if (x0 < 0.) {
            for (int i = count - 1; i >= 0; --i) {
                if (segment(i, -end(shell[i]))) return volume;
            }
            if (b2 < radius * radius) {
                point += d * (x - x0);
                return ground;
            }
        }
        for (int i = 0; i < count; ++i) {
            if (segment(i, end(shell[i + 1]))) return volume;
        }
        return escape;
    }

    struct Result { double first{}, later{}; };
    // Trace backwards from the receiver. Explicitly connect to the sun at
    // every physical vertex. There is no radiance at the atmosphere lid.
    Result walk(Samples &rng, V3 pos, V3 d, V3 sunDir, double firstBoundary = -1.) const {
        Result result;
        double weight = 1.;
        V3 origin = pos;
        for (int order = 0; ; ++order) {
            Medium m{};
            auto event = next(rng, pos, d, m);
            if (event == escape) break;
            // A measured local surface may terminate the first sightline.
            // Its unscattered contribution is integrated separately.
            if (order == 0 && firstBoundary >= 0. &&
                (event == ground || norm2(pos - origin) >= firstBoundary * firstBoundary))
                break;
            double h = event == ground ? 0. : m.h;
            double mu = dot(pos, sunDir) / (radius + h);
            double t = band(solarMap.atHeight(h, mu), channel);
            double add;
            if (event == ground) {
                weight *= p.ground;
                add = weight * t * std::max(0.,mu) / pi;
                d = rng.around(unit(pos), std::sqrt(rng()));
            } else {
                auto angle = phase(dot(d,sunDir),p.g);
                add = weight * t * (angle.ray * m.r + angle.particle * m.m) / m.loss;
                weight *= m.scatter() / m.loss;
                d = scatter(rng, d, m);
            }
            if (order == 0) result.first = add;
            else result.later += add;
            if (weight < .08 || order >= 12) {
                double survive = std::min(.8, weight / .08);
                if (rng() >= survive) break;
                weight /= survive;
            }
        }
        return result;
    }
};

struct Moment {
    double sum = 0, squares = 0;
    int n = 0;
    void add(double x) { sum += x; squares += x * x; ++n; }
    double mean() const { return sum / n; }
    double error() const { return std::sqrt(std::max(0., squares/n - mean()*mean())/(n - 1)); }
};
} // namespace skycheck
