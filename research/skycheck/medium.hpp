#pragma once

// Standalone atmosphere variants for the radiometry lab and aerial tests.
// All lengths in km. Inputs are normalised by extraterrestrial solar irradiance.
#include "air.hpp"

namespace skycheck {
using fly::V3;
using fly::air::Scatter;
using fly::air::Sun;
using fly::air::expMinus;
using fly::air::horizon;
using fly::air::outer;
using fly::air::ozone;
using fly::air::radius;
using fly::air::rayleigh;
using fly::air::tangent;
using fly::air::toSpace;
using fly::air::top;
using fly::air::white;
using fly::hadamard;
using fly::pack;
using fly::pi;

inline V3 divide(V3 a, V3 b) {
    return {a.x / b.x, a.y / b.y, a.z / b.z};
}

struct Coefficients {
    V3 molecular, aerosol, extinction;
    V3 scatter() const { return molecular + aerosol; }
};

struct Profile {
    V3 aerosolLoss;
    double scale, ssa, g, ground;
    V3 molecular{rayleigh}, absorption{ozone};

    Coefficients at(double h) const {
        V3 r = molecular * std::exp(-h * .125);
        V3 m = aerosolLoss * std::exp(-h / scale);
        return {r, m * ssa, r + m + absorption * std::max(0., 1 - std::abs(h - 25) / 15)};
    }
};

inline Profile aerosol(double tau500, double angstrom, double scale = 2., double ssa = .95,
                       double g = .6, double ground = .18) {
    auto loss = [&](double nm) { return tau500 * std::pow(nm / 500, -angstrom) / scale; };
    return {{loss(680), loss(550), loss(440)}, scale, ssa, g, ground};
}

inline constexpr Profile clear{white * fly::air::mieLoss, 1.2, fly::air::mie / fly::air::mieLoss,
                               .8, .18};
inline const Profile coastal = aerosol(.05, 1.2);
inline constexpr V3 tint{1., .982, .965};

struct Phase {
    double ray, particle;
    V3 apply(const Coefficients &c) const { return c.molecular * ray + c.aerosol * particle; }
};
inline Phase phase(double mu, double g) {
    double k = 1 + g * g - 2 * g * mu;
    double r = (3 / (16 * pi)) * (1 + mu * mu);
    return {r, r * 2 * (1 - g * g) / ((2 + g * g) * k * std::sqrt(k))};
}

// The engine uses analytic ozone integration and a truncated exponential
// integral. The lab instead splits each arc at every ozone kink and integrates
// all coefficients together. Ten Gauss points on each smooth interval.
inline V3 direct(const Profile &p, double h, double mu) {
    if (mu < horizon(h)) return {};
    constexpr double u[]{.1488743389816312, .4333953941292472, .6794095682990244,
                         .8650633666889845, .9739065285171717};
    constexpr double w[]{.2955242247147529, .2692667193099963, .2190863625159820,
                         .1494513491505806, .0666713443086881};
    double r = radius + h, x = r * mu, b2 = r * r - x * x;
    V3 tau{};
    auto leg = [&](double a, double end) {
        for (double z : {10., 25., 40., top}) {
            if (a >= end) break;
            double b = std::min(end, std::sqrt(std::max(0., (radius + z) * (radius + z) - b2)));
            if (b <= a) continue;
            double mid = .5 * (a + b), l = .5 * (b - a);
            auto loss = [&](double d) { return p.at(std::sqrt(d * d + b2) - radius).extinction; };
            for (int i = 0; i < 5; ++i) {
                tau += (loss(mid - l * u[i]) + loss(mid + l * u[i])) * (w[i] * l);
            }
            a = b;
        }
    };
    if (x < 0) leg(0, -x);
    leg(std::max(0., x), std::sqrt(outer * outer - b2));
    return expMinus(tau);
}

// Same coordinates as the production Sun so the result can be uploaded
// directly or sampled on the CPU.
template <class Grid> void solar(Grid &grid, const Profile &p) {
    const double extent = tangent(top);
    for (int y = 0; y < grid.height; ++y) {
        double rho = extent * y / (grid.height - 1);
        double r = std::sqrt(radius * radius + rho * rho);
        double h = r - radius, lo = top - h;
        for (int x = 0; x < grid.width; ++x) {
            double d = lo + (extent + rho - lo) * x / (grid.width - 1);
            double cos0 = d > 0 ? (extent * extent - rho * rho - d * d) / (2 * r * d) : 1;
            grid.at(x, y) = pack(direct(p, h, std::clamp(cos0, horizon(h), 1.)), 1);
        }
    }
}

template <int Dim> struct SolarMap : fly::air::Table<Dim, Dim> {
    V3 atHeight(double h, double mu) const {
        h = std::clamp(h, 0., top);
        if (mu < horizon(h)) return {};
        double lo = top - h, rho = tangent(h);
        return this->sample((toSpace(h, mu) - lo) / (rho + tangent(top) - lo), rho / tangent(top));
    }
};

struct LightGrid {
    static constexpr int width = Scatter::width;
    static constexpr int height = Scatter::height;
    double up[width], side[width];

    LightGrid() {
        for (int x = 0; x < width; ++x) {
            double lo = (std::sqrt(.68) - .2) / 1.6;
            double t = (1 + lo) * x / (width - 1) - lo;
            up[x] = std::clamp(t * (.2 + .8 * std::abs(t)), -.2, 1.);
            side[x] = std::sqrt(std::max(0., 1 - up[x] * up[x]));
        }
    }

    static double altitude(int y) { return top * y * y / ((height - 1.) * (height - 1.)); }
};

inline double boundary(double h, double mu, bool ground) {
    if (!ground) return toSpace(h, mu);
    if (h <= 0.) return 0.;
    double x = -(radius + h) * mu, t2 = h * (2 * radius + h);
    return t2 / (x + std::sqrt(std::max(0., x * x - t2)));
}

// Retain the current isotropic feedback closure as the baseline, changing
// only the profile. Elevation quadrature integrates solid angle, not flux.
inline void isotropic(const Sun &sun, Scatter &scatter, const Profile &p, int elev = 8,
                      int azimuth = 3, int steps = 20, Scatter *groundUnit = nullptr) {
    LightGrid sky;
    for (int y = 0; y < sky.height; ++y) {
        double h = sky.altitude(y), r = radius + h, cut = horizon(h);
        V3 source[sky.width]{}, reflected[sky.width]{}, gain{};
        for (int pole : {-1, 1}) {
            for (int j = 0; j < elev; ++j) {
                double t = (j + .5) / elev, span = pole - cut;
                double mu = cut + span * t * t, side = std::sqrt(1 - mu * mu);
                double length = boundary(h, mu, pole < 0);
                double weight = std::abs(span) * t / elev;
                V3 T = white;
                auto add = [&](double d, double z, V3 factor, bool ground) {
                    double distance = d / (radius + z);
                    double up = r / (radius + z) + distance * mu;
                    for (int a = 0; a < azimuth; ++a) {
                        double lateral = distance * side * std::cos(pi * (a + .5) / azimuth);
                        for (int x = 0; x < sky.width; ++x) {
                            double c = up * sky.up[x] + lateral * sky.side[x];
                            V3 L = sun.atHeight(z, c);
                            if (ground) L *= std::max(c, 0.);
                            (ground ? reflected[x] : source[x]) += hadamard(factor, L);
                        }
                    }
                };
                double start = 0;
                for (int i = 1; i <= steps; ++i) {
                    double f = double(i) / steps;
                    double end = length * f * (pole < 0 ? 2 - f : f);
                    double d = (start + end) * .5;
                    double z = std::max(0., std::sqrt(r * r + d * (d + 2 * r * mu)) - radius);
                    auto medium = p.at(z);
                    auto tr = expMinus(medium.extinction * (end - start));
                    auto k = hadamard(T, divide(hadamard(white - tr, medium.scatter()),
                                              medium.extinction)) * weight;
                    gain += k;
                    add(d, z, k / (4 * pi * azimuth), false);
                    T = hadamard(T, tr);
                    start = end;
                }
                if (pole < 0) add(length, 0., T * (weight / (pi * azimuth)), true);
            }
        }
        for (int x = 0; x < sky.width; ++x) {
            scatter.at(x, y) = pack(divide(source[x] + p.ground * reflected[x], white - gain), 1);
            if (groundUnit) groundUnit->at(x, y) = pack(divide(reflected[x], white - gain), 1);
        }
    }
}

inline void setup(Sun &sun, Scatter &scatter, const Profile &p) {
    solar(sun, p);
    isotropic(sun, scatter, p);
}

// Evaluate the current isotropic feedback with arbitrary per-channel
// ground return. Both fields share the same solar map and quadrature.
struct GroundSplit {
    Scatter black, ground;
    void build(const Sun &sun, Profile p) {
        p.ground = 0.;
        isotropic(sun, black, p, 8, 3, 20, &ground);
    }
    V3 atHeight(double h, double mu, V3 rho) const {
        return black.atHeight(h, mu) + hadamard(ground.atHeight(h, mu), rho);
    }
};
} // namespace skycheck
