#pragma once
#include "terrain.hpp"
#include <array>
#include <type_traits>

// CPU counterpart of shaders/erosion.glsl. World XY is in metres. Supply
// Lakes::water for all basins, or a single fixed plane independent of the eye.
namespace fly::erosion {
struct Sample {
    double height, dx, dy; // m, m/m east, m/m north
};

namespace detail {
// Differentiate the CPU expression directly, independently of the shader's
// explicit Jacobian. Height-only instantiations use double throughout.
struct Jet {
    double h, x, y;

    constexpr Jet(double value, double eastRate = 0., double northRate = 0.)
        : h(value), x(eastRate), y(northRate) {}

    friend constexpr Jet operator+(Jet a, Jet b) { return {a.h + b.h, a.x + b.x, a.y + b.y}; }

    friend constexpr Jet operator-(Jet a, Jet b) { return {a.h - b.h, a.x - b.x, a.y - b.y}; }

    friend constexpr Jet operator*(Jet a, Jet b) {
        return {a.h * b.h, a.h * b.x + a.x * b.h, a.h * b.y + a.y * b.h};
    }

    friend constexpr Jet operator/(Jet a, Jet b) {
        double r = a.h / b.h;
        return {r, (a.x - r * b.x) / b.h, (a.y - r * b.y) / b.h};
    }
};

inline double value(Jet a) {
    return a.h;
}

inline double value(double a) {
    return a;
}

inline double root(double x) {
    return std::sqrt(x);
}

inline Jet root(Jet x) {
    double p = std::sqrt(x.h);
    return {p, .5 * x.x / p, .5 * x.y / p};
}

template <class T> inline T ease(T u) {
    return u * u * (3. - 2. * u);
}

using Quad = std::array<double, 4>;

template <class T> inline T bilinear(const Quad &z, T x, T y) {
    auto lo = z[0] + x * (z[1] - z[0]), hi = z[2] + x * (z[3] - z[2]);
    return lo + y * (hi - lo);
}

// Two signed components from one PCG permutation per lattice vertex.
template <class T> struct Vec2 {
    T x, y;
};

template <bool second = true, class T> inline Vec2<T> noise(T x, T y, uint32_t layer) {
    auto i = int(std::floor(value(x))), j = int(std::floor(value(y)));
    x = ease(x - i);
    y = ease(y - j);
    constexpr uint32_t dX = 747796405u, dY = 0x9e3779b9u, dZ = 0x85ebca77u;
    uint32_t p = dX * uint32_t(i) + dY * uint32_t(j) + dZ * layer + 2891336453u;
    auto random = [](uint32_t seed) {
        auto h = ((seed >> ((seed >> 28) + 4)) ^ seed) * 277803737u;
        return h ^ (h >> 22);
    };
    Quad left, right;
    int k = 0;
    for (uint32_t seed : {p, p + dX, p + dY, p + dY + dX}) {
        auto h = random(seed);
        left[k] = (double(h & 65535u) - 32767.5) / 32768.;
        if constexpr (second) {
            right[k] = (double(h >> 16) - 32767.5) / 32768.;
        }
        k++;
    }
    return {bilinear(left, x, y), second ? bilinear(right, x, y) : T(0.)};
}

// Fit on four disjoint survey windows. Used by the offline evaluation as
// well as the reference implementation. The shader specializes these values.
struct Model {
    double a = 3.375, b = 1.5625, gain = 1., curve = .5, damp = .04;
    double bend = .875, span = 8., phase = 1.75, shape = 2.5;
};

struct Cell {
    const Grades *grades = nullptr;
    Quad h, tx, ty, roughness, slope2, limitX, limitY;
    unsigned protectedMask{};
    int i, j;

    // Tangents face the opposite corner of the current cell. At a reversal
    // use zero. Otherwise the smaller absolute secant controls the slope cap.
    static double slope(double a, double b, double &limit) {
        double sum = a + b;
        limit = .5 * std::max(0., std::abs(sum) - std::abs(a - b));
        return std::clamp(sum * .5, -1.5 * limit, 1.5 * limit);
    }

    template <class Fetch> Cell(int u, int v, const Fetch &fetch, double level) : i(u), j(v) {
        double q[4][4];
        constexpr double edge = 3. / 16.;
        unsigned sea = 0, below = 0, above = 0;
        for (int y = 0; y < 4; y++) {
            for (int x = 0; x < 4; x++) {
                double z = fetch(u + x - 1, v + y - 1);
                q[y][x] = z;
                int k = x + 4 * y;
                sea |= unsigned(z <= edge) << k;
                if (level > 0.) {
                    below |= unsigned(z <= level + edge) << k;
                    above |= unsigned(z >= level - edge) << k;
                }
            }
        }
        for (int n = 0; n < 4; n++) {
            int x = 1 + (n & 1), y = 1 + (n >> 1);
            h[n] = q[y][x];
            double ax = h[n] - q[y][3 * (x - 1)], bx = q[y][3 - x] - h[n];
            double ay = h[n] - q[3 * (y - 1)][x], by = q[3 - y][x] - h[n];
            tx[n] = slope(ax, bx, limitX[n]);
            ty[n] = slope(ay, by, limitY[n]);
            roughness[n] = std::abs(ax - bx) + std::abs(ay - by);
            slope2[n] = ((ax + bx) * (ax + bx) + (ay + by) * (ay + by)) * .0025;
            // Shift the 3x3 neighbourhood mask over the packed 4x4 stencil.
            unsigned near = 0x777u << ((n & 1) + 2 * (n & 2));
            if ((near & sea) || ((near & below) && (near & above))) {
                protectedMask |= 1u << n;
            }
        }
    }

    template <class T> T smooth(T x, T y) const {
        T a = ease(x), b = ease(y);
        return bilinear(h, a, b) + x * (1. - x) * bilinear(tx, x, b) +
               y * (1. - y) * bilinear(ty, a, y);
    }

    // At full strength the shortest possible transformed secant of length
    // d is d²/(2L) up to L, then at least d-L/2. Interpolating the two
    // tangent caps preserves the convex hull for every intermediate strength.
    static double reduction(double tangent, double d, double span) {
        double u = std::min(d, span);
        double cap = 1.5 * (d - u * (1. - u * (.5 / span)));
        return tangent - std::clamp(tangent, -cap, cap);
    }

    template <class T> T base(T x, T y, const Model &m) const {
        if (protectedMask == 15) {
            return bilinear(h, x, y);
        }
        T u = ease(x), v = ease(y);
        Quad amount{}, strength{};
        for (int n = 0; n < 4; n++) {
            double c = roughness[n], s = slope2[n];
            amount[n] = m.gain * c / (c * (1. + s * m.damp) + m.curve);
            strength[n] = m.bend * s * c / ((1. + s) * (c + m.curve));
        }
        T amp = bilinear(amount, u, v);
        auto d = noise(m.a * (x + i) + m.b * (y + j), m.a * (y + j) - m.b * (x + i), 0u);
        // Even out angular power between control vertices. The odd cubic
        // maps [-1,1] onto itself and preserves derivative matching.
        auto warp = [&](T t, T noiseValue, int index) {
            T f = t * (1. - t);
            T q = amp * noiseValue;
            if (m.shape > 0.) {
                q = q * (1. - m.shape * f);
                q = q * (1.5 - .5 * q * q);
            }
            return t + ((index & 1) ? -1. : 1.) * f * q;
        };
        T a = warp(x, d.x, i);
        T b = warp(y, d.y, j);
        T r = smooth(a, b);
        if (m.bend > 0.) {
            T beta = bilinear(strength, u, v);
            T phase =
                m.phase *
                noise<false>(.375 * (x + i) - .25 * (y + j), .375 * (y + j) + .25 * (x + i), 13u).x;
            // Shift the layer boundaries coherently over the landscape.
            auto move = [&](double z) {
                T q = z / m.span + phase;
                int band = int(std::floor(value(q)));
                T f = q - band;
                return ((band & 1) ? -m.span : m.span) * f * (1. - f);
            };
            T sx = ease(a), sy = ease(b);
            T lower = (1. - sx) * move(h[0]) + sx * move(h[1]);
            T upper = (1. - sx) * move(h[2]) + sx * move(h[3]);
            Quad ex, ey;
            for (int n = 0; n < 4; n++) {
                ex[n] = reduction(tx[n], limitX[n], m.span);
                ey[n] = reduction(ty[n], limitY[n], m.span);
            }
            T correction = lower + sy * (upper - lower) - a * (1. - a) * bilinear(ex, a, sy) -
                           b * (1. - b) * bilinear(ey, sx, b);
            T shifted = r + beta * correction;
            // Invert f + w*f*(1-f) using the cancellation-free quadratic root.
            T q = shifted / m.span + phase;
            int k = int(std::floor(value(q)));
            T f = q - k;
            T w = ((k & 1) ? -1. : 1.) * beta;
            T inv = 2. * f / ((1. + w) + root((1. + w) * (1. + w) - 4. * w * f));
            r = shifted + m.span * (inv - f);
        }
        if (protectedMask) {
            Quad guard{};
            for (int n = 0; n < 4; n++) {
                guard[n] = (protectedMask >> n) & 1u;
            }
            r = r + bilinear(guard, u, v) * (bilinear(h, x, y) - r);
        }
        // Eliminate roundoff at exact control vertices without changing the derivative.
        if ((value(x) == 0. || value(x) == 1.) && (value(y) == 0. || value(y) == 1.)) {
            r = r + (h[int(value(x)) + 2 * int(value(y))] - value(r));
        }
        return r;
    }

    template <class T> T sample(T x, T y, const Model &m = {}) const {
        T z = base(x, y, m);
        if (!grades) {
            return z;
        }
        T u = x * 4., v = y * 4.;
        int a = std::min(3, int(value(u))), b = std::min(3, int(value(v)));
        u = u - a;
        v = v - b;
        Quad corrections{}, weights{};
        for (int k = 0; k < 4; ++k) {
            unsigned packed = grades->at(i * 4 + a + (k & 1), j * 4 + b + (k >> 1));
            corrections[k] = (int16_t(packed) >> 4) / 128.;
            weights[k] = (packed & 15) / 15.;
        }
        return z + bilinear(weights, u, v) * (bilinear(h, x, y) + bilinear(corrections, u, v) - z);
    }

    // Interpolate the same SW–NE triangles as Relief::create, before morph.
    // x and y are local survey fractions in [0,1). stepCell divides 1.
    Sample ground(double x, double y, double stepCell) const {
        double u = x / stepCell, v = y / stepCell;
        double a = std::floor(u), b = std::floor(v);
        u -= a;
        v -= b;
        a *= stepCell;
        b *= stepCell;
        bool lower = u >= v;
        double z0 = sample(a, b);
        double z1 = lower ? sample(a + stepCell, b) : sample(a, b + stepCell);
        double z2 = sample(a + stepCell, b + stepCell);
        double dx = lower ? z1 - z0 : z2 - z1, dy = lower ? z2 - z1 : z1 - z0;
        double spacing = gridStep * stepCell;
        return {z0 + u * dx + v * dy, dx / spacing, dy / spacing};
    }
};

inline Cell read(const Terrain &field, int i, int j, double waterLevel,
                 std::span<const uint8_t> lakeMask) {
    bool interior = i > 0 && j > 0 && i < field.width - 2 && j < field.height - 2;
    Cell cell(
        i, j,
        [&](int a, int b) {
            if (!interior) {
                a = std::clamp(a, 0, field.width - 1);
                b = std::clamp(b, 0, field.height - 1);
            }
            return altitude(field.values[size_t(b) * field.width + a]);
        },
        waterLevel);
    if (field.grades.active(i, j)) {
        cell.grades = &field.grades;
    }
    if (lakeMask.size() == field.values.size()) {
        auto p = lakeMask.data() + size_t(j) * field.width + i;
        cell.protectedMask |= (p[0] != 0) | ((p[1] != 0) << 1) | ((p[field.width] != 0) << 2) |
                              ((p[field.width + 1] != 0) << 3);
    }
    return cell;
}

template <class T>
inline T query(const Terrain &field, double x, double y, double waterLevel,
               std::span<const uint8_t> lakeMask = {}) {
    double u = (x - field.origin.x) / gridStep, v = (y - field.origin.y) / gridStep;
    if (!(u >= 0 && v >= 0 && u < field.width - 1 && v < field.height - 1)) {
        return -112.;
    }
    int i = int(u), j = int(v);
    if constexpr (std::is_same_v<T, double>) {
        if (i == u && j == v) {
            return altitude(field.values[size_t(j) * field.width + i]);
        }
    }
    Cell cell = read(field, i, j, waterLevel, lakeMask);
    if constexpr (std::is_same_v<T, Jet>) {
        return cell.sample(Jet{u - i, 1. / gridStep, 0}, Jet{v - j, 0, 1. / gridStep});
    } else {
        return cell.sample(u - i, v - j);
    }
}
} // namespace detail

inline Sample surface(const Terrain &field, double x, double y, double waterLevel = 0.) {
    auto r = detail::query<detail::Jet>(field, x, y, waterLevel);
    return {r.h, r.x, r.y};
}

inline double height(const Terrain &field, double x, double y, double waterLevel = 0.) {
    return detail::query<double>(field, x, y, waterLevel);
}

inline Sample surface(const Terrain &field, double x, double y, std::span<const uint8_t> lakeMask) {
    auto r = detail::query<detail::Jet>(field, x, y, 0., lakeMask);
    return {r.h, r.x, r.y};
}

inline double height(const Terrain &field, double x, double y, std::span<const uint8_t> lakeMask) {
    return detail::query<double>(field, x, y, 0., lakeMask);
}

// Exact contact with a regular, uncollapsed patch. Supply the actual spacing
// in survey intervals, e.g. .25, .125 or .0625 for 2.5, 1.25 or .625 m.
inline Sample ground(const Terrain &field, double x, double y, std::span<const uint8_t> lakeMask,
                     double stepCell) {
    double u = (x - field.origin.x) / gridStep, v = (y - field.origin.y) / gridStep;
    if (!(u >= 0 && v >= 0 && u < field.width - 1 && v < field.height - 1 && stepCell > 0. &&
          stepCell <= 1.)) {
        return {-112., 0., 0.};
    }
    int i = int(u), j = int(v);
    return detail::read(field, i, j, 0., lakeMask).ground(u - i, v - j, stepCell);
}
} // namespace fly::erosion
