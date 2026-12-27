#pragma once
#include "loft.hpp"
#include <algorithm>
#include <array>

namespace fly::wyvern::spectacles {
// Millimetres from the eyes. Two closed contours share stations, so
// the brow can get heavier towards the electronics without thickening
// the lower rim. The ends follow the aperture instead of a scaled oval.
struct Rim {
    double x, z, brow, edge;
};

constexpr Rim rim[]{
    {11.3, 5.0, 5.2, 4.0},      {12.7, 10.5, 6.1, 12.7},    {16.6, 13.7, 10.3, 17.4},
    {23.7, 16.0, 20.0, 20.4},   {33.0, 17.75, 32., 22.7},   {42.4, 18.6, 45., 23.7},
    {50.8, 18.1, 55., 23.7},    {55., 17., 64., 23.3},      {57.65, 15.8, 73.2, 22.0},
    {59.55, 13.8, 74.4, 18.6},  {60.65, 11.0, 73.3, 10.6},  {61.1, 7.8, 68.6, 7.8},
    {60.95, 2.1, 65.8, 2.4},    {59.5, -5.7, 63.4, -6.8},   {56.4, -13.6, 59.7, -14.8},
    {51.6, -17.8, 53.8, -20.4}, {44.2, -20.2, 45., -23.3},  {33.8, -21.05, 34., -24.65},
    {24., -19.4, 24., -23.4},   {19.3, -15.9, 16.6, -19.1}, {15.8, -10.65, 11.3, -12.1},
    {13.1, -4.2, 7.9, -4.0}};
constexpr int stations = std::size(rim) * 3;

inline double spline(double a, double b, double c, double d, double t) {
    return b + .5 * t * (c - a + t * (2. * a - 5. * b + 4. * c - d + t * (3. * (b - c) + d - a)));
}

inline Rim outline(double u) {
    constexpr int n = std::size(rim);
    double q = u * n;
    int i = int(std::floor(q));
    auto at = [&](auto field) {
        return spline(rim[(i + n - 1) % n].*field, rim[(i + n) % n].*field,
                      rim[(i + 1 + n) % n].*field, rim[(i + 2 + n) % n].*field, q - i);
    };
    return {at(&Rim::x), at(&Rim::z), at(&Rim::brow), at(&Rim::edge)};
}

// Gentle face form and pantoscopic tilt, shared by lens and rebate.
inline double front(double x, double z) {
    return 34.6 - .00355 * x * x + .106 * z - .0014 * z * z;
}

inline V3 at(double x, double y, double z) {
    // The corner aperture is the common datum of the renderer and
    // wearable camera. Coordinates above are relative to its frame.
    return eye + V3{.001 * x, .001 * y, .001 * (z - 14.) + spectacleCamera.z};
}

inline void bezel(Builder &b, double side) {
    // Section through the acetate, going around the moulded edges.
    constexpr double section[][2] = {{0., .20},   {.037, .06}, {.16, 0.},   {.84, 0.},
                                     {.96, .053}, {1., .18},   {1., .80},   {.96, .95},
                                     {.84, 1.},   {.16, 1.},   {.037, .94}, {0., .80}};
    constexpr unsigned depth = std::size(section);
    auto first = uint32_t(b.vertices.size());
    auto point = [&](int i, int j) {
        auto r = outline(double(i) / stations);
        auto [w, t] = section[(j + depth) % depth];
        double x = std::lerp(r.x, r.brow, w), z = std::lerp(r.z, r.edge, w);
        double corner = std::clamp((x - 52.) / 15., 0., 1.);
        double pad = std::clamp((19. - x) / 10., 0., 1.);
        double thickness = 5.1 + 4. * corner + 4.8 * pad;
        return at(side * x, front(x, z) - t * thickness, z);
    };
    for (int j = 0; j <= int(depth); ++j) {
        for (int i = 0; i <= stations; ++i) {
            auto p = point(i, j);
            auto u = unit(point(i + 1, j) - point(i - 1, j));
            auto v = unit(point(i, j + 1) - p) + unit(p - point(i, j - 1));
            V3 n = unit(cross(v, u)) * side;
            b.vertices.push_back({pack(p, frameResin), pack(n, 1.), {0, 0, 6, 0}});
        }
    }
    b.grid(first, stations, depth, side > 0.);
}

inline double edge(double t) {
    return std::copysign(std::pow(std::abs(t), .45), t);
}

inline void bridge(Builder &b) {
    b.patch(
        frameResin, 16, 12,
        [](double u, double v) {
            double x = 24. * v - 12.;
            double h = x * x / 144.;
            double z = 11.2 - 1.6 * h + edge(std::cos(2. * pi * u)) * (4.4 + 3.1 * h);
            return at(x, front(x, z) - 4.25 + 4.3 * edge(std::sin(2. * pi * u)), z);
        },
        true, true);
}

inline void temple(Builder &b, double side) {
    // Taper into a narrow ear hook. A compliant bend around the
    // temporal bone gives the temple room to clear the ear.
    auto arm = [&](double u, double v) {
        double hook = std::max(0., (v - .67) / .33);
        double t = std::min(1., 1.95 * v);
        double swell = t * t * (3. - 2. * t);
        double w = std::clamp((v - .42) / .38, 0., 1.);
        double narrow = w * w * (3. - 2. * w);
        double r = 2. * pi * u;
        double x = 70. + 15. * swell + 5.4 * std::sin(v * pi * .98) - 5.8 * hook * hook;
        double y = 15. - 147. * v;
        double rise = std::clamp((v - .36) / .435, 0., 1.);
        double z =
            15.8 - 7. * v + 3.9 * swell - 19. * hook * hook + 8.5 * rise * rise * (3. - 2. * rise);
        return at(side * (x + (4.2 - 1.65 * narrow) * edge(std::cos(r))), y,
                  z + (6.4 - 3. * narrow + 1.6 * hook) * edge(std::sin(r)));
    };
    b.patch(frameResin, 12, 24, arm, side < 0., true);
    b.ellipsoid(frameResin, arm(0., 1.) - east * (.00255 * side), {.0026, .0048, .0051}, 12, 6);
    b.detail = 1;
    b.rod(frameResin, at(side * 71., 10., 11.), at(side * 71., 10., 21.), .00135, -1, 12);
    b.detail = 0;
}

inline void optics(Builder &b, double side) {
    V3 centre = eye + spectacleCamera;
    centre.x = side * std::abs(centre.x);
    V3 axis = V3{0., std::cos(rad(6.5)), -std::sin(rad(6.5))};
    b.detail = 1;
    b.tube(frameResin, centre - axis * .00061, axis, .00297, .00034, 24);
    b.detail = 0;
    b.rod(frameResin, centre - axis * .008, centre - axis * .00038, .00318, .0027, 24);
    b.detail = side < 0. ? 2 : 3;
    b.ellipsoid(frameResin, centre - axis * .0006, {.00267, .0006, .00267}, 24, 8);
    b.detail = 0;
}

// Support of the upper ear helix under each arm, in millimetres. A
// rounded window follows the ear contact patch. A box alone lets a
// single vertex entering the patch change the entire arm flex.
using Supports = std::array<double, 2>;

inline Supports flex(const Model &m) {
    Supports support{82., 82.};
    for (auto i = m.headBegin; i < m.headBegin + m.headCount; ++i) {
        auto &v = m.vertices[i];
        if (v.point.w != float(complexion)) {
            continue;
        }
        V3 p = (v.point.xyz() - eye) * 1000.;
        double h = std::max(0., std::abs(p.z - 12.) - 1.9);
        double l = std::max(0., std::abs(p.y + 100.) - 5.);
        double &x = support[p.x > 0.];
        x = std::max(x, std::abs(p.x) - .24 * h * h - .03 * l * l);
    }
    for (double &x : support) {
        x = std::min(x, 97.) - 85.2;
    }
    return support;
}

// The compliant arm spans the rigid hinge and the end of the hook.
// x' = x + a s(y), hence the inverse transpose of the Jacobian sends
// ny to ny - a s'(y) nx. Refit by the *difference* for repeat loads.
inline void conform(Model &m, Supports before = {}) {
    auto after = flex(m);
    for (auto i = m.headBegin + m.headCount; i < m.vertices.size(); ++i) {
        auto &v = m.vertices[i];
        if (v.point.w != float(frameResin)) {
            continue;
        }
        double r = (.015 + eye.y - v.point.y) / .147;
        if (r <= .36) {
            continue;
        }
        double offset =
            (v.point.x > 0. ? .001 : -.001) * (after[v.point.x > 0.] - before[v.point.x > 0.]);
        double a = std::clamp((r - .36) / .435, 0., 1.);
        double b = std::clamp((r - .825) / .19, 0., 1.);
        double dx = offset * (a * a * (3. - 2. * a) - b * b * (3. - 2. * b));
        double slope = offset * (b * (1. - b) / .19 - a * (1. - a) / .435) * (6. / .147);
        v.point.x += float(dx);
        V3 n = v.normal.xyz();
        n.y -= slope * n.x;
        v.normal = pack(unit(n), v.normal.w);
    }
}

inline void mount(Builder &b) {
    b.part = 6;
    b.detail = 0;
    bridge(b);
    for (double side : {-1., 1.}) {
        bezel(b, side);
        temple(b, side);
        optics(b, side);
    }
    conform(b);
    b.part = 0;
}

inline void lenses(Builder &b) {
    b.part = 6;
    for (double side : {-1., 1.}) {
        b.patch(
            frameResin, stations, 5,
            [&](double u, double v) {
                auto r = outline(u);
                double x = std::lerp(36., r.x, v * 1.012), z = std::lerp(-1., r.z, v * 1.012);
                return at(side * x, front(x, z) - 1.5 - .0015 * (x - 36.) * (x - 36.), z);
            },
            side > 0., true);
    }
    b.part = 0;
}
} // namespace fly::wyvern::spectacles
