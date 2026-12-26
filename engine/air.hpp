#pragma once
#include "space.hpp"
#include <array>

namespace fly::air {
// Altitudes in kilometres inside this module. RGB coefficients per kilometre.
constexpr double radius = 6371., top = 96., outer = radius + top;
constexpr V3 rayleigh{.005802, .013558, .033100};
constexpr V3 ozone{.000650, .001881, .000085};
constexpr double mie = .003996, mieLoss = .004440;
constexpr V3 white{1, 1, 1};

inline double tangent(double h) {
    return std::sqrt(h * (2 * radius + h));
}

inline double horizon(double h) {
    return -tangent(h) / (radius + h);
}

inline double toSpace(double h, double mu) {
    double p = (radius + h) * mu;
    return std::sqrt(p * p + (top - h) * (outer + radius + h)) - p;
}

inline V3 expMinus(V3 a) {
    return {std::exp(-a.x), std::exp(-a.y), std::exp(-a.z)};
}

inline V3 extinction(double h) {
    return rayleigh * std::exp(-h / 8) + white * (mieLoss * std::exp(-h / 1.2)) +
           ozone * std::max(0., 1 - std::abs(h - 25) / 15);
}

V3 transmission(double h, double mu);

template <int W, int H> struct Table {
    static constexpr int width = W, height = H;
    std::array<F4, W * H> pixels;

    F4 &at(int x, int y) { return pixels[y * W + x]; }

    V3 sample(double u, double v) const {
        double a = std::clamp(u, 0., 1.) * (W - 1), b = std::clamp(v, 0., 1.) * (H - 1);
        int x = std::min(int(a), W - 2), y = std::min(int(b), H - 2);
        auto row = [&](int i) {
            return pixels[i * W + x].xyz() * (1 - (a - x)) + pixels[i * W + x + 1].xyz() * (a - x);
        };
        return row(y) * (1 - (b - y)) + row(y + 1) * (b - y);
    }
};

struct Sun : Table<128, 128> {
    void build();
    V3 atHeight(double h, double mu) const;
};
} // namespace fly::air

namespace fly::air {
struct Scatter : Table<40, 24> {
    // Isotropic in-scattering for unit solar irradiance, including ground return.
    void build(const Sun &sun, int elevationSteps = 8, int azimuthSteps = 3, int along = 20);
    V3 atHeight(double h, double mu) const;
};
} // namespace fly::air
