#pragma once
#include "space.hpp"
#include <array>
#include <cstdint>
#include <vector>

namespace fly::joint {
// Sample the two local fracture families in a pair of oblique charts.
// U,V are the horizontal components of the two steep joints' normals.
// Each slip preserves z and the *other* horizontal chart coordinate.
// Consequently inverse slip visits the same samples in reverse order.
constexpr V3 U{.139173101, .990268069, 0.}, V{-.933580426, -.358367950, 0.};
constexpr double det = U.x * V.y - U.y * V.x;
constexpr V3 dualU{V.y / det, -V.x / det, 0.}, dualV{-U.y / det, U.x / det, 0.};
constexpr int side = 256;

struct Charts {
    struct Codes {
        int16_t east, north;
    };

    std::array<Codes, side * side> values;
    Charts();
    std::vector<std::array<int16_t, 4>> atlas() const;

    double sample(double x, double y, int k) const {
        int i = int(std::floor(x)), j = int(std::floor(y));
        auto get = [&](int a, int b) {
            auto h = values[(b & (side - 1)) * side + (a & (side - 1))];
            return k ? h.north : h.east;
        };
        auto row = [&](int b) { return get(i, b) + (get(i + 1, b) - get(i, b)) * (x - i); };
        double r = row(j);
        return (r + (row(j + 1) - r) * (y - j)) * (4. / 32767.);
    }
};

inline double slip(const Charts &f, double p, double z, int k, V3 scale) {
    double x = p + (k ? .140540835 : .052407779) * z;
    double y = k ? .898794046 * z - .433854129 * p : .787 * z - .616 * p;
    return f.sample(x, y, k) * scale.x + f.sample(5.17 * x, 5.17 * y, k) * scale.y +
           f.sample(26.87 * x, 26.87 * y, k) * scale.z;
}

inline V3 move(const Charts &f, V3 p, V3 gain, bool reverse = false) {
    double u = dot(U, p), v = dot(V, p);
    if (reverse) {
        u -= slip(f, v, p.z, 1, gain);
        v -= slip(f, u, p.z, 0, gain);
    } else {
        v += slip(f, u, p.z, 0, gain);
        u += slip(f, v, p.z, 1, gain);
    }
    return dualU * u + dualV * v + V3{0., 0., p.z};
}
} // namespace fly::joint
