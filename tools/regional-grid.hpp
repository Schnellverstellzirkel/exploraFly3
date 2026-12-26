#pragma once
#include "heights.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <stdexcept>

namespace regional {
using fly::gridSide;
using fly::gridStep;
constexpr double degrees = 180. / std::numbers::pi;

struct Location {
    double lat, lon;
};

// Down-project a metric east/north tangent plane onto WGS84. Rotate longitude
// away before converting to ECEF. This also keeps +Y aligned with true north
// at the centre, with no UTM zone boundary inside the window.
struct Tangent {
    static constexpr double a = 6378137., f = 1. / 298.257223563, b = a * (1. - f);
    static constexpr double e2 = f * (2 - f), ep2 = e2 / (1 - e2);
    double lon, c, s, r;

    explicit Tangent(Location centre)
        : lon(centre.lon), c(std::cos(centre.lat / degrees)), s(std::sin(centre.lat / degrees)),
          r(a / std::sqrt(1. - e2 * s * s)) {}

    Location operator()(double east, double north) const {
        double x = r * c - north * s;
        double z = r * (1 - e2) * s + north * c;
        double p = std::sqrt(x * x + east * east);
        // Bowring's parametric-latitude estimate, RFC 7459 Appendix.
        double u = p * (1. - f), inv = 1. / std::sqrt(u * u + z * z);
        double cu = u * inv, su = z * inv;
        double lat = std::atan2(z + ep2 * b * su * su * su, p - e2 * a * cu * cu * cu);
        return {lat * degrees, lon + std::atan2(east, x) * degrees};
    }
};

struct GridPoint {
    double e, n;
};

// ISN93 / Lambert 1993, EPSG:3057 via EPSG:9802. The national survey uses
// GRS80 with a null datum translation to WGS84 (EPSG:1952, 1 m accuracy).
struct IsN93 {
    static constexpr double f = 1. / 298.257222101, e2 = f * (2. - f);

    static double m(double lat) {
        double s = std::sin(lat / degrees);
        return std::cos(lat / degrees) / std::sqrt(1. - e2 * s * s);
    }

    static double logT(double lat) {
        double e = std::sqrt(e2), s = std::sin(lat / degrees);
        return e * std::atanh(e * s) - std::atanh(s);
    }

    double n = std::log(m(64.25) / m(65.75)) / (logT(64.25) - logT(65.75));
    double r1 = Tangent::a * m(64.25) / n;

    double radius(double lat) const { return r1 * std::exp(n * (logT(lat) - logT(64.25))); }

    double r0 = radius(65.);

    GridPoint operator()(Location p) const {
        double theta = n * (p.lon + 19.) / degrees, r = radius(p.lat);
        return {500000. + r * std::sin(theta), 500000. + r0 - r * std::cos(theta)};
    }
};

// EPSG 9807, fourth order in the third flattening. Easting and northing
// refer to the UTM zone of the actual survey, even in the MGRS overlap.
inline GridPoint utm(Location p, int zone) {
    constexpr double n = Tangent::f / (2. - Tangent::f), n2 = n * n;
    constexpr double B = Tangent::a / (1. + n) * (1. + n2 / 4. + n2 * n2 / 64.);
    constexpr double k = .9996 * B;
    constexpr double h[] = {n * (.5 + n * (-2. / 3. + n * (5. / 16. + n * 41. / 180.))),
                            n2 * (13. / 48. + n * (-.6 + n * 557. / 1440.)),
                            n2 * n * (61. / 240. - n * 103. / 140.), n2 * n2 * (49561. / 161280.)};
    double e = std::sqrt(Tangent::e2);
    double lon = (p.lon - (6 * zone - 183)) / degrees, lat = p.lat / degrees;
    double t = std::sinh(std::asinh(std::tan(lat)) - e * std::atanh(e * std::sin(lat)));
    double u = std::atan2(t, std::cos(lon));
    double v = std::atanh(std::sin(lon) / std::sqrt(1. + t * t));
    double north = u, east = v;
    for (int i = 0; i < 4; ++i) {
        double d = 2. * (i + 1);
        north += h[i] * std::sin(d * u) * std::cosh(d * v);
        east += h[i] * std::cos(d * u) * std::sinh(d * v);
    }
    return {500000. + k * east, (p.lat >= 0. ? 0. : 10000000.) + k * north};
}

// Piecewise affine projection knots are small enough to stay cacheable even
// while decoding the full 10 m optical images. Vertex and pixel grids differ
// by half a cell in the 20 m cover footprint.
template <int side> class Projection {
    static constexpr int stride = 16, columns = side / stride + 1;
    std::vector<GridPoint> points;

  public:
    Projection(Location origin, int zone) : points(size_t(side) * columns) {
        static_assert(gridSide % side == 0 && side % stride == 0);
        constexpr int step = gridSide / side;
        Tangent map(origin);
        auto point = [&](int i, int j) {
            double x = gridStep * (step * i + .5 * (step - 1) - gridSide / 2);
            double y = gridStep * (step * j + .5 * (step - 1) - gridSide / 2);
            return utm(map(x, y), zone);
        };
        double worst = 0.;
        for (int j = 0; j < side; ++j) {
            auto row = points.data() + j * columns;
            row[0] = point(0, j);
            for (int i = 1; i < columns; ++i) {
                auto a = row[i - 1], b = point(i * stride, j),
                     m = point(i * stride - stride / 2, j);
                row[i] = b;
                worst = std::max(worst, std::hypot(m.e - .5 * (a.e + b.e), m.n - .5 * (a.n + b.n)));
            }
        }
        std::printf("UTM zone %d · max projected segment midpoint drift %.6f m\n", zone, worst);
        if (worst > .001) {
            throw std::runtime_error("Regional projection too coarse");
        }
    }

    static constexpr size_t size() { return size_t(side) * side; }

    GridPoint operator[](size_t index) const {
        int i = int(index % side), j = int(index / side);
        const auto *q = points.data() + j * columns + i / stride;
        double t = double(i % stride) / stride;
        return {std::lerp(q[0].e, q[1].e, t), std::lerp(q[0].n, q[1].n, t)};
    }
};

inline void writeSurface(const char *output, const std::vector<float> &z) {
    auto file = std::fopen(output, "wb");
    if (!file || std::fwrite(z.data(), sizeof(float), z.size(), file) != z.size() ||
        std::fclose(file)) {
        throw std::runtime_error("Failed to save regional heights");
    }
}

// Use centred derivatives where possible. At a local extremum or a plateau
// the monotone limiter zeros the derivative, avoiding moats around shorelines.
inline double tangent(double a, double b) {
    if (a * b <= 0.) {
        return 0.;
    }
    double m = .5 * (a + b);
    return std::copysign(std::min(std::abs(m), 2 * std::min(std::abs(a), std::abs(b))), m);
}

inline double hermite(double a, double b, double c, double d, double t) {
    double delta = c - b, m = tangent(b - a, delta), n = tangent(delta, d - c);
    return b + t * (m + t * (3 * delta - 2 * m - n + t * (m + n - 2 * delta)));
}

inline double sample(const float *z, int stride, double u, double v) {
    auto row = [&](int j) {
        auto p = z + j * stride;
        return hermite(p[-1], p[0], p[1], p[2], u);
    };
    return hermite(row(-1), row(0), row(1), row(2), v);
}

struct Survey {
    int w, h;
    std::vector<float> z;

    Survey(int width, int height) : w(width), h(height), z(size_t(w) * h) {}

    double at(double x, double y) const {
        if (!(x >= 1. && x < w - 2 && y >= 1. && y < h - 2)) {
            throw std::runtime_error("Regional sample outside survey");
        }
        int i = int(x), j = int(y);
        return sample(z.data() + size_t(j) * w + i, w, x - i, y - j);
    }
};
} // namespace regional
