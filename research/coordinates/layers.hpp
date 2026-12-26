#pragma once
#include "points.hpp"

// Independent height layers with staggered horizontal rows. Each point is
// addressable using a 32-bit block number and a 64-bit index in that block.
namespace points::layers {
using std::uint64_t;

struct Address {
    uint32_t block, lo, hi;
};

static_assert(sizeof(Address) == 12);
constexpr int64_t nx = 4600, ny = 5305, nz = 176;
constexpr int64_t xy_count = 1 << 21, z_count = 1 << 22;
constexpr int64_t a = 890435, b = 772102, c = 727273;
constexpr double unit = 0x1p-34;
constexpr int64_t edge = int64_t(limit.x / unit), top = int64_t(limit.z / unit);
constexpr Index bias{nx * xy_count / 2, ny * xy_count / 2, nz * z_count / 2};
static_assert(nx * ny * nz <= (int64_t{1} << 32));
static_assert((bias.x - 2) * 2 * a >= edge && (bias.y - 2) * 2 * b >= edge &&
              (bias.z - 2) * 2 * c >= top);
static_assert(edge + 4 * a < (int64_t{1} << 53));

inline uint64_t payload(Address p) {
    return p.lo | (uint64_t(p.hi) << 32);
}

inline Address pack_address(Index i) {
    const uint64_t x = uint64_t(i.x + bias.x), y = uint64_t(i.y + bias.y),
                   z = uint64_t(i.z + bias.z);
    const auto block = ((z >> 22) * ny + (y >> 21)) * nx + (x >> 21);
    const auto low = (x & (xy_count - 1)) | ((y & (xy_count - 1)) << 21) | (z << 42);
    return {uint32_t(block), uint32_t(low), uint32_t(low >> 32)};
}

inline Index block_origin(uint32_t block) {
    const auto row = block / uint32_t(nx);
    return {(block % nx) * xy_count - bias.x, (row % ny) * xy_count - bias.y,
            (row / ny) * z_count - bias.z};
}

inline Index indices(Index base, uint64_t low) {
    return {base.x + int64_t(low & (xy_count - 1)), base.y + int64_t((low >> 21) & (xy_count - 1)),
            base.z + int64_t(low >> 42)};
}

inline Index site(Index i) {
    // At a box face project the candidate back onto the closed box. This
    // cannot increase its distance from any point inside the box.
    return {std::clamp((2 * i.x + (i.y & 1)) * a, -edge, edge),
            std::clamp(2 * i.y * b, -edge, edge), std::clamp(2 * i.z * c, -top, top)};
}

inline Point position(Index t) {
    return {double(t.x) * unit, double(t.y) * unit, double(t.z) * unit};
}

inline Point decode_shared(Index base, uint64_t low) {
    return position(site(indices(base, low)));
}

inline Point restore(Address p) {
    return decode_shared(block_origin(p.block), payload(p));
}

// The input has already been checked. All candidate distances and tie
// breaks are integer-exact. Both choices use the very same height index.
inline int64_t rounded_ratio(int64_t n, int64_t d) {
    return n >= 0 ? (n + d / 2) / d : -((-n + d / 2) / d);
}

inline Address store(Point p) {
    if (!(std::abs(p.x) <= limit.x && std::abs(p.y) <= limit.y && std::abs(p.z) <= limit.z)) {
        throw std::out_of_range("outside the experimental box");
    }
    const Index t{std::llround(p.x / unit), std::llround(p.y / unit), std::llround(p.z / unit)};
    const auto k = rounded_ratio(t.z, 2 * c);
    const Index even{rounded_ratio(t.x, 2 * a), 2 * rounded_ratio(t.y, 4 * b), k};
    const Index odd{rounded_ratio(t.x - a, 2 * a), 2 * rounded_ratio(t.y - 2 * b, 4 * b) + 1, k};
    const auto cost = [&](Index i) {
        const auto v = site(i);
        const auto dx = t.x - v.x, dy = t.y - v.y;
        return dx * dx + dy * dy;
    };
    return pack_address(cost(even) <= cost(odd) ? even : odd);
}

inline double radius() {
    // The circumradius of a horizontal triangle, combined with half the
    // layer spacing. Include rounding the three input axes to 'unit'.
    const double r = double(a * a + 4 * b * b) / double(4 * b);
    return (std::hypot(r, double(c)) + std::sqrt(3.) / 2) * unit;
}
} // namespace points::layers
