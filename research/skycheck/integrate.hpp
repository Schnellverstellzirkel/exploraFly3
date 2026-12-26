#pragma once
#include "medium.hpp"

namespace skycheck {
inline double horizontal(double z) { return std::sqrt(std::max(0., 1 - z * z)); }
inline double luma(V3 x) { return dot(x, V3{.2126, .7152, .0722}); }
inline double stop(double x, double y) { return std::log2(std::max(x, 1.e-14) / std::max(y, 1.e-14)); }
inline double stop(V3 x, V3 y) { return stop(luma(hadamard(x, tint)), luma(hadamard(y, tint))); }

struct Ray {
    double h, mu, sun, azimuth;
    double angle() const { return mu * sun + horizontal(mu) * horizontal(sun) * azimuth; }
    bool ground() const { return mu < horizon(h); }
};

struct Radiance {
    V3 single{}, multi{}, surface{}, T{white};
    V3 total() const { return single + multi + surface; }
};

inline constexpr V3 ocean{.024, .061, .079};
struct Approx {
    const Scatter &source;
    V3 bottom{ocean};
    const Scatter *surfaceFlux{};
    V3 at(double h, double sun, double, double) const { return source.atHeight(h, sun); }
    V3 reflect(double sun, V3 trans) const {
        auto diffuse=(surfaceFlux ? *surfaceFlux : source).atHeight(0, sun);
        return hadamard(bottom, trans * (std::max(0., sun) / pi) + diffuse);
    }
};

// Reference marches use a uniform spatial step. Production comparisons also
// exercise the original quadratic spacing, including paths hitting ground.
enum class Spacing { linear, quadratic, endpoints };
template <class Grid, class Bounce>
Radiance integrate(const Profile &p, const Grid &sun, const Bounce &indirect, Ray ray, int steps,
                   Spacing spacing = Spacing::linear) {
    double nu = ray.angle(), r = radius + ray.h, radial = r * ray.mu;
    double distance = boundary(ray.h, ray.mu, ray.ground());
    auto scatter = phase(nu, p.g);
    Radiance out;
    double start = 0;
    for (int i = 1; i <= steps; ++i) {
        double f = double(i) / steps;
        if (spacing == Spacing::quadratic) f *= f;
        if (spacing == Spacing::endpoints) {
            double toward = std::clamp(-radial / std::max(distance, 1.e-12), 0., 1.);
            f = f * (2 * toward + f * (1 - 2 * toward));
        }
        double end = distance * f;
        double d = .5 * (start + end), dt = end - start;
        start = end;
        double rad = std::sqrt(r * r + d * (2 * radial + d));
        double h = std::clamp(rad - radius, 0., top);
        double mu = (radial + d) / rad, muSun = (r * ray.sun + d * nu) / rad;
        auto air = p.at(h);
        V3 tr = expMinus(air.extinction * dt);
        V3 W = hadamard(out.T, divide(white - tr, air.extinction));
        out.single += hadamard(W, hadamard(scatter.apply(air), sun.atHeight(h, muSun)));
        out.multi += hadamard(W, hadamard(air.scatter(), indirect.at(h, muSun, mu, nu)));
        out.T = hadamard(out.T, tr);
    }
    if (ray.ground()) {
        double mu = (r * ray.sun + distance * nu) / radius;
        out.surface = hadamard(out.T, indirect.reflect(mu, sun.atHeight(0., mu)));
    }
    return out;
}

// Integrate horizontal irradiance divided by pi. For an isotropic L and a
// full visible hemisphere this returns L exactly. The collimated beam stays
// separate to avoid counting the solar disc twice.
template <class Grid, class Bounce>
V3 diffuse(const Profile &p, const Grid &sun, const Bounce &indirect, double h, double muSun,
           int elevations = 36, int azimuths = 48, int steps = 80) {
    V3 out{};
    for (int i = 0; i < elevations; ++i) {
        double mu = (i + .5) / elevations;
        for (int a = 0; a < azimuths; ++a) {
            double az = std::cos(pi * (a + .5) / azimuths);
            auto L = integrate(p, sun, indirect, {h, mu, muSun, az}, steps, Spacing::quadratic);
            out += L.total() * mu;
        }
    }
    return out * (2. / (elevations * azimuths));
}
} // namespace skycheck
