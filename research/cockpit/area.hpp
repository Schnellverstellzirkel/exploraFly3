#pragma once
#include <array>
#include <cmath>

// Intersect the actual screen-space unit pixel with the two edges of
// an infinite straight pointer. Shoelace area is an independent oracle.
struct ClipPoint {
    double x, y;
};

inline double reference(double nx, double ny, double c, double radius) {
    std::array<ClipPoint, 8> p{{{-.5, -.5}, {.5, -.5}, {.5, .5}, {-.5, .5}}}, out;
    int count = 4;
    for (double sign : {-1., 1.}) {
        int n = 0;
        auto d = [&](ClipPoint v) { return radius - sign * (c + nx * v.x + ny * v.y); };
        for (int i = 0; i < count; ++i) {
            ClipPoint a = p[i], b = p[(i + 1) % count];
            double da = d(a), db = d(b);
            if (da >= 0.) {
                out[n++] = a;
            }
            if ((da >= 0.) != (db >= 0.)) {
                double t = da / (da - db);
                out[n++] = {std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t)};
            }
        }
        count = n;
        for (int i = 0; i < n; ++i) {
            p[i] = out[i];
        }
    }
    double area = 0.;
    for (int i = 0; i < count; ++i) {
        auto a = p[i], b = p[(i + 1) % count];
        area += a.x * b.y - a.y * b.x;
    }
    return .5 * area;
}
