#pragma once
#include "terrain.hpp"
#include <algorithm>
#include <limits>

// Geometric diagnostic for the offline selection tool.
namespace fly::itinerary::survey {
constexpr double none = std::numeric_limits<double>::infinity();

// First contact from above. Starting clearance is c. If the quadratic
// falls and rises within a cell, the entrance root is still the smaller
// positive root. Select the expression avoiding cancellation.
inline double contact(double a, double b, double c) {
    if (c <= 0.) {
        return 0.;
    }
    if (b >= 0. && a >= 0.) {
        return none;
    }
    double disc = b * b - 4. * a * c;
    if (disc < 0.) {
        return none;
    }
    double root = std::sqrt(disc);
    return b > 0. ? (-b - root) / (2. * a) : 2. * c / (root - b);
}

struct Axis {
    double start, speed, next{}, stride{};
    int count, index{}, sign{};

    Axis(double u, double rate, int points) : start(u), speed(rate), count(points - 1) {}

    bool clip(double &lo, double &hi) const {
        if (speed == 0.) {
            return start >= 0. && start < count;
        }
        double a = -start / speed;
        double b = (count - start) / speed;
        lo = std::max(lo, std::min(a, b));
        hi = std::min(hi, std::max(a, b));
        return lo < hi;
    }

    void begin(double t) {
        index = std::clamp(int(start + t * speed), 0, count - 1);
        sign = speed < 0. ? -1 : 1;
        stride = speed ? std::abs(1. / speed) : none;
        next = speed ? std::max(t, (index + (speed > 0.) - start) / speed) : none;
    }

    bool advance(double t) {
        if (next > t) {
            return true;
        }
        index += sign;
        next += stride;
        return index >= 0 && index < count;
    }
};

// Tangent plane at the eye, as in shaders/grid.glsl. Clamp the search
// against the sea plane first. Outside the survey only the sea can be hit.
inline double intersect(const Terrain &f, Point eye, V3 ray) {
    constexpr double limit = 15000.;
    double curve = (ray.x * ray.x + ray.y * ray.y) / (2. * 6371000.);
    double sea = contact(curve, ray.z, eye.z);
    double fallback = sea <= limit ? sea : 0.;
    double t = 0., stop = std::min(limit, sea);
    if (ray.z > 0.) {
        stop = std::min(stop, (altitude(UINT16_MAX) - eye.z) / ray.z);
    }
    V3 p = (eye - f.origin) / gridStep;
    Axis x(p.x, ray.x / gridStep, f.width);
    Axis y(p.y, ray.y / gridStep, f.height);
    if (!x.clip(t, stop) || !y.clip(t, stop)) {
        return fallback;
    }
    x.begin(t);
    y.begin(t);
    while (t < stop) {
        double end = std::min({x.next, y.next, stop});
        auto s = f.values.data() + y.index * f.width + x.index;
        auto row = s + f.width;
        double high = altitude(std::max({s[0], s[1], row[0], row[1]}));
        if (eye.z + ray.z * (ray.z < 0. ? end : t) <= high) {
            double u = p.x + t * x.speed - x.index;
            double v = p.y + t * y.speed - y.index;
            double h = altitude(s[0]);
            double dx = altitude(s[1]) - h;
            double dy = altitude(row[0]) - h;
            double xy = altitude(row[1]) - altitude(row[0]) - dx;
            // Substitute the straight XY ray in h + dx u + dy v + xy u v.
            // Expand locally at cell entry to keep u and v close to [0,1].
            double c = eye.z + t * (ray.z + t * curve) - (h + dx * u + (dy + xy * u) * v);
            double b = ray.z + 2. * curve * t - ((dx + xy * v) * x.speed + (dy + xy * u) * y.speed);
            double a = curve - xy * x.speed * y.speed;
            double dt = contact(a, b, c);
            if (dt <= end - t) {
                return t + dt;
            }
        }
        t = end;
        if (!x.advance(t) || !y.advance(t)) {
            break;
        }
    }
    return fallback;
}
} // namespace fly::itinerary::survey
