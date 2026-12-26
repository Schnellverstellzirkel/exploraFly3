#pragma once
// Standalone numerical experiment. Distances are in metres. The probes use
// raw triples for both points and displacements in one implicit frame.
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace points {
using std::int32_t;
using std::int64_t;
using std::uint32_t;

template <typename T> struct XYZ {
    T x, y, z;
    bool operator==(const XYZ &) const = default;
};

using Point = XYZ<double>;
using Local = XYZ<float>;
using Code = XYZ<uint32_t>;
using Index = XYZ<int64_t>;

static_assert(sizeof(Point) == 24 && sizeof(Local) == 12 && sizeof(Code) == 12);
static_assert(std::numeric_limits<float>::is_iec559 && std::numeric_limits<float>::digits == 24);
static_assert(std::numeric_limits<double>::is_iec559 && std::numeric_limits<double>::digits == 53);

constexpr Point limit{500000, 500000, 31250};
constexpr double step = 0x1p-13;
constexpr float tick = 0x1p-14f;

enum Grid { Axis, Rows, BCC };

inline Point operator-(Point a, Point b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

inline Point operator+(Point a, Point b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

inline Local narrow(Point d) {
    return {float(d.x), float(d.y), float(d.z)};
}

inline Point widen(Local d) {
    return {d.x, d.y, d.z};
}

inline double norm2(Point d) {
    return d.x * d.x + d.y * d.y + d.z * d.z;
}

// A signed 33-bit index on each horizontal axis and a signed 30-bit Z.
// Put the two high bits in the bottom of the third word. No signed overflow.
inline Code pack(Index q) {
    return {uint32_t(q.x), uint32_t(q.y),
            (uint32_t(q.z) << 2) | (uint32_t(q.y < 0) << 1) | uint32_t(q.x < 0)};
}

inline int32_t signed_bits(uint32_t x) {
    return std::bit_cast<int32_t>(x);
}

inline int32_t z_index(Code c) {
    return signed_bits(c.z) >> 2;
}

template <Grid G> inline uint32_t shift(Code c) {
    if constexpr (G == BCC) {
        return (c.z >> 2) & 1u;
    }
    if constexpr (G == Rows) {
        return c.y & 1u;
    }
    return 0;
}

// Recover exact integer coordinates, in half-steps, before any conversion.
template <Grid G> inline Index unpack(Code c) {
    constexpr int64_t wrap = int64_t{1} << 32;
    const auto x = int64_t(c.x) - (c.z & 1u) * wrap;
    const auto y = int64_t(c.y) - ((c.z >> 1) & 1u) * wrap;
    const auto p = shift<G>(c);
    return {2 * x + p, 2 * y + (G == BCC ? p : 0u), z_index(c)};
}

template <Grid G> inline Point decode(Code c) {
    const auto t = unpack<G>(c);
    return {double(t.x) * tick, double(t.y) * tick, double(t.z) * tick};
}

// The two staggered formats are unions of two rectangular grids. Find the
// nearest point on each, then compare. Ties between grids go to the even one.
template <Grid G> inline Code encode(Point a) {
    if (!(std::abs(a.x) <= limit.x && std::abs(a.y) <= limit.y && std::abs(a.z) <= limit.z)) {
        throw std::out_of_range("outside the experimental box");
    }
    const double x = a.x / step, y = a.y / step, z = a.z / step;
    const auto nearest = [](double t) { return int64_t(std::nearbyint(t)); };
    if constexpr (G == Axis) {
        return pack({nearest(x), nearest(y), nearest(2 * z)});
    }
    Index even, odd;
    if constexpr (G == Rows) {
        even = {nearest(x), 2 * nearest(y / 2), nearest(2 * z)};
        odd = {nearest(x - .5), 2 * nearest((y - 1) / 2) + 1, even.z};
    } else {
        even = {nearest(x), nearest(y), 2 * nearest(z)};
        odd = {nearest(x - .5), nearest(y - .5), 2 * nearest(z - .5) + 1};
    }
    // At a face of the test box an odd layer can tie just outside it.
    // Resolve these ties inwards so decoded positions remain valid inputs.
    constexpr auto xy = int64_t(limit.x / step), zz = int64_t(limit.z / tick);
    odd.x = std::clamp(odd.x, -xy, xy - 1);
    odd.y = std::clamp(odd.y, -xy + (G == Rows ? 1 : 0), xy - 1);
    if constexpr (G == BCC) {
        odd.z = std::clamp(odd.z, -zz + 1, zz - 1);
    }
    const Code e = pack(even), o = pack(odd);
    return norm2(decode<G>(e) - a) <= norm2(decode<G>(o) - a) ? e : o;
}

// For KNOWN nearby endpoints only. Take the difference of the low words
// modulo 2^32, then interpret as signed. Must have |delta| < 131072 m per
// axis after quantization. Otherwise use decode<G>(b) - decode<G>(a).
template <Grid G> inline Code low_ticks(Code c) {
    const auto p = shift<G>(c);
    return {2u * c.x + p, 2u * c.y + (G == BCC ? p : 0u), uint32_t(z_index(c))};
}

inline float local_axis(uint32_t b, uint32_t a) {
    return float(signed_bits(b - a)) * tick;
}

template <Grid G> inline Local near_delta(Code b, Code a) {
    const auto u = low_ticks<G>(b), v = low_ticks<G>(a);
    return {local_axis(u.x, v.x), local_axis(u.y, v.y), local_axis(u.z, v.z)};
}
} // namespace points
