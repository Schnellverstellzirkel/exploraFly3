#pragma once
#include <algorithm>
#include <cmath>

namespace fly {
// Right-handed. X east, Y north, Z up. Metres, seconds, radians.
constexpr double pi = 3.14159265358979323846;

constexpr double rad(double degrees) {
    return degrees * (pi / 180);
}

constexpr double deg(double radians) {
    return radians * (180 / pi);
}

struct V3 {
    double x{}, y{}, z{};

    constexpr V3 operator-() const { return {-x, -y, -z}; }

    constexpr V3 operator+(V3 b) const { return {x + b.x, y + b.y, z + b.z}; }

    constexpr V3 operator-(V3 b) const { return {x - b.x, y - b.y, z - b.z}; }

    constexpr V3 operator*(double k) const { return {x * k, y * k, z * k}; }

    constexpr V3 operator/(double k) const { return *this * (1 / k); }

    constexpr V3 &operator+=(V3 b) { return *this = *this + b; }

    constexpr V3 &operator-=(V3 b) { return *this = *this - b; }

    constexpr V3 &operator*=(double k) { return *this = *this * k; }
};

constexpr V3 east{1, 0, 0}, north{0, 1, 0}, zenith{0, 0, 1};

constexpr V3 hadamard(V3 a, V3 b) {
    return {a.x * b.x, a.y * b.y, a.z * b.z};
}

constexpr V3 operator*(double k, V3 v) {
    return v * k;
}

constexpr double dot(V3 a, V3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

constexpr V3 cross(V3 a, V3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

constexpr double norm2(V3 v) {
    return dot(v, v);
}

inline double length(V3 v) {
    return std::sqrt(norm2(v));
}

inline V3 unit(V3 v, V3 fallback = north) {
    double s = norm2(v);
    return s > 1e-28 ? v / std::sqrt(s) : fallback;
}

// Only a displacement can be sent across the render boundary as a local position.
struct Point {
    double x{}, y{}, z{};

    constexpr V3 operator-(Point b) const { return {x - b.x, y - b.y, z - b.z}; }

    constexpr Point operator+(V3 v) const { return {x + v.x, y + v.y, z + v.z}; }

    constexpr Point operator-(V3 v) const { return *this + (-v); }

    constexpr Point &operator+=(V3 v) { return *this = *this + v; }
};

struct alignas(16) F4 {
    float x{}, y{}, z{}, w{};

    constexpr V3 xyz() const { return {x, y, z}; }
};

constexpr F4 pack(V3 v, double w = 0) {
    return {float(v.x), float(v.y), float(v.z), float(w)};
}

// Columns in world space. Positive heading turns east, elevation pitches up,
// positive bank lowers the right wing. Valid through both poles.
struct Axes {
    V3 right = east, forward = north, up = zenith;

    constexpr V3 world(V3 v) const { return right * v.x + forward * v.y + up * v.z; }

    constexpr V3 local(V3 v) const { return {dot(right, v), dot(forward, v), dot(up, v)}; }
};

inline Axes orientation(double heading, double elevation = 0, double bank = 0) {
    V3 x{std::cos(heading), -std::sin(heading), 0};
    V3 f = cross(zenith, x) * std::cos(elevation) + zenith * std::sin(elevation);
    V3 r = x * std::cos(bank) - cross(x, f) * std::sin(bank);
    return {r, f, cross(r, f)};
}
} // namespace fly
