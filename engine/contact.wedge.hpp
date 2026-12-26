#pragma once
#include "contact.bounds.hpp"

namespace fly::contact {
struct Triangle {
    V3 a, b, c;

    Triangle operator+(V3 v) const { return {a + v, b + v, c + v}; }
};

// Canonical square half, 0 <= y <= x <= size, with a planar top
// and solid ground extending down. Swap X and Y for the upper half.
struct Wedge {
    double gx, gy, size = spacing;

    double clearance(V3 p) const { return p.z - gx * p.x - gy * p.y; }

    V3 surface(V3 p) const {
        if (p.y > p.x) {
            p.x = p.y = .5 * (p.x + p.y);
        }
        p.x = std::clamp(p.x, 0., size);
        p.y = std::clamp(p.y, 0., size);
        p.z = gx * p.x + gy * p.y;
        return p;
    }

    // Reconstruct a witness only after an interval survives. Clipping
    // the projected triangle against the footprint gives at most six
    // corners. Linear clearance is minimal at one of these corners.
    bool lowest(Triangle p, V3 &point) const {
        V3 a[8]{p.a, p.b, p.c}, b[8];
        auto clip = [](const V3 *from, int n, V3 *to, V3 normal, double limit) {
            if (!n) {
                return 0;
            }
            V3 q = from[n - 1];
            double d = dot(q, normal) - limit;
            int k = 0;
            for (int i = 0; i < n; ++i) {
                V3 r = from[i];
                double f = dot(r, normal) - limit;
                if ((d > 0.) != (f > 0.)) {
                    to[k++] = q + (r - q) * (d / (d - f));
                }
                if (f <= 0.) {
                    to[k++] = r;
                }
                d = f;
                q = r;
            }
            return k;
        };
        int n = clip(a, 3, b, east, size + cushion);
        n = clip(b, n, a, -north, cushion);
        n = clip(a, n, b, north - east, cushion * 2);
        if (!n) {
            return false;
        }
        point = b[0];
        for (int i = 1; i < n; ++i) {
            if (clearance(b[i]) < clearance(point)) {
                point = b[i];
            }
        }
        return true;
    }
};

struct Interval {
    double low = 0., high = 1.;

    // Keep only times with d + v t <= 0. Most axes need no division.
    bool clip(double d, double v) {
        if (d > 0.) {
            if (d + v > 0.) {
                return false;
            }
            low = std::max(low, -d / v);
        } else if (d + v > 0.) {
            high = std::min(high, -d / v);
        }
        return low <= high;
    }

    // Translating triangle against fixed downward triangular prism.
    // On nonhorizontal axes the terrain has support on the upward
    // side only. Horizontal axes have two finite supports.
    bool cast(const Triangle &p, V3 travel, Wedge terrain) {
        auto axis = [&](V3 n) {
            if (n.z < 0.) {
                n = -n;
            }
            double a = dot(n, p.a), b = dot(n, p.b), c = dot(n, p.c);
            double v = dot(n, travel);
            double s = (n.x + terrain.gx * n.z) * terrain.size;
            double t = s + (n.y + terrain.gy * n.z) * terrain.size;
            double error = 1.e-10 * (std::abs(n.x) + std::abs(n.y) + n.z);
            if (!clip(std::min({a, b, c}) - std::max({0., s, t}) - error, v)) {
                return false;
            }
            return n.z != 0. || clip(std::min({0., s, t}) - std::max({a, b, c}) - error, -v);
        };
        if (!axis({-terrain.gx, -terrain.gy, 1.}) || !axis(east) || !axis(north) ||
            !axis(north - east)) {
            return false;
        }
        V3 ab = p.b - p.a, bc = p.c - p.b, ca = p.a - p.c;
        if (!axis(cross(ab, bc))) {
            return false;
        }
        V3 e{1., 0., terrain.gx}, f{0., 1., terrain.gy};
        for (V3 d : {ab, bc, ca}) {
            if (!axis({d.y, -d.x, 0.}) || !axis(cross(d, e)) || !axis(cross(d, f)) ||
                !axis(cross(d, e + f))) {
                return false;
            }
        }
        return true;
    }
};
} // namespace fly::contact
