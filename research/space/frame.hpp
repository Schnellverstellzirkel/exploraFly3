#pragma once
#include "../../engine/camera.hpp"
#include "../coordinates/layers.hpp"
#include <cstddef>
#include <span>

// Camera placement for the 96-bit sites in ../coordinates. Every point is
// independent on entry. Only the optional grouped reader shares block IDs.
namespace local {
using fly::Axes;
using fly::Camera;
using fly::Point;
using fly::V3;
using points::Index;
using points::layers::Address;
using std::int64_t;
using std::size_t;
using std::uint32_t;
namespace grid = points::layers;
constexpr V3 pitch{grid::a * grid::unit, 2 * grid::b *grid::unit, 2 * grid::c *grid::unit};
constexpr Index extent{2 * grid::xy_count, grid::xy_count, grid::z_count};
constexpr size_t lanes = 16;

// Offset is used by shaders/view.glsl. View already includes the rotation.
// A vector has no origin. Its input is a world-space displacement.
enum class Space { offset, view, vector };

inline double inner(V3 a, V3 p) {
    return std::fma(a.z, p.z, std::fma(a.y, p.y, a.x * p.x));
}

inline V3 rotate(const Axes &axes, V3 p) {
    return {inner(axes.right, p), inner(axes.forward, p), inner(axes.up, p)};
}

template <Space S> inline V3 convert(const Camera &c, V3 p) {
    if constexpr (S == Space::offset) {
        return p;
    }
    return rotate(c.axes, p);
}

template <Space S> inline V3 locate(const Camera &c, Point p) {
    static_assert(S != Space::vector);
    return convert<S>(c, p - c.eye);
}

inline Point restore(Address a) {
    const auto p = grid::restore(a);
    return {p.x, p.y, p.z};
}

// Prefix end in points. The indices within a group are stored as packets
// of up to 16 low words followed by their high words, without any padding.
// Output has the same packets with three arrays instead of two.
struct Group {
    uint32_t block, end;
};

static_assert(sizeof(Group) == 8);

struct Anchor {
    int64_t index;
    double remainder;
};

// One quotient per frame axis. Correct a quotient rounded onto a half
// integer. FMA evaluates the residual even for a provisional wrong anchor.
inline Anchor nearest(double value, double step) {
    double q = std::nearbyint(value / step);
    const double r = std::fma(q, step, -value);
    q += double(r < -.5 * step) - double(r > .5 * step);
    const auto k = int64_t(q);
    return {k, double(k) * step - value};
}

inline Index start(uint32_t block) {
    const auto k = grid::block_origin(block);
    return {2 * k.x, k.y, k.z};
}

inline bool interior(Index p) {
    // All block edges except the outermost ones lie within the box.
    static_assert((2 * grid::bias.x - extent.x) * pitch.x < points::limit.x &&
                  (grid::bias.y - extent.y) * pitch.y < points::limit.y &&
                  (grid::bias.z - extent.z) * pitch.z < points::limit.z);
    return p.x > -2 * grid::bias.x && p.x + extent.x < 2 * grid::bias.x && p.y > -grid::bias.y &&
           p.y + extent.y < grid::bias.y && p.z > -grid::bias.z && p.z + extent.z < grid::bias.z;
}

inline Index low(Address a) {
    const auto k = grid::indices({}, grid::payload(a));
    return {2 * k.x + (k.y & 1), k.y, k.z};
}

struct Pivot {
    Index index;
    V3 remainder;

    explicit Pivot(Point eye) {
        const auto x = nearest(eye.x, pitch.x);
        const auto y = nearest(eye.y, pitch.y);
        const auto z = nearest(eye.z, pitch.z);
        index = {x.index, y.index, z.index};
        remainder = {x.remainder, y.remainder, z.remainder};
    }

    Index base(Index p) const { return {p.x - index.x, p.y - index.y, p.z - index.z}; }

    V3 exact(Index b, Index k) const {
        return {std::fma(double(k.x + b.x), pitch.x, remainder.x),
                std::fma(double(k.y + b.y), pitch.y, remainder.y),
                std::fma(double(k.z + b.z), pitch.z, remainder.z)};
    }

    // At |k| >= 20 every relevant binary32 midpoint is on the tick grid.
    // Compare the residuals with that grid once per frame. Check each of
    // the 39 remaining products directly. See README for the proof.
    static bool certified(double x, double step) {
        const auto a = float(x);
        if (double(a) == x && std::nearbyint(x * 0x1p42) == x * 0x1p42) {
            return true;
        }
        const auto t = x / grid::unit;
        const auto u = double(a) / grid::unit;
        if (!(std::floor(t) < u && u < std::floor(t) + 1.) ||
            std::abs(t - std::nearbyint(t)) <= 0x1p-9) {
            return false;
        }
        for (int k = -19; k <= 19; ++k) {
            const auto one = std::fma(float(k), float(step), a);
            const auto two = float(std::fma(double(k), step, x));
            if (std::bit_cast<uint32_t>(one) != std::bit_cast<uint32_t>(two)) {
                return false;
            }
        }
        return true;
    }

    bool floatPhase() const {
        return certified(remainder.x, pitch.x) && certified(remainder.y, pitch.y) &&
               certified(remainder.z, pitch.z);
    }

    static bool near(Index b) {
        constexpr int64_t m = 1 << 24;
        return b.x >= -m && b.x + extent.x - 1 <= m && b.y >= -m && b.y + extent.y - 1 <= m &&
               b.z >= -m && b.z + extent.z - 1 <= m;
    }
};

// The fast display path moves the conversion into the frame, once.
// Camera-space xyz remains right, forward, up. Depth is y.
struct Folded {
    fly::F4 right, forward, up;

    explicit Folded(const Camera &c, const Pivot &p) {
        const auto row = [&](V3 a) {
            return fly::pack(fly::hadamard(a, pitch), inner(a, p.remainder));
        };
        right = row(c.axes.right);
        forward = row(c.axes.forward);
        up = row(c.axes.up);
    }

    template <Space S> V3 display(const Pivot &p, Index b, Index k) const {
        static_assert(S != Space::vector);
        const float x = float(k.x) + float(b.x), y = float(k.y) + float(b.y),
                    z = float(k.z) + float(b.z);
        if constexpr (S == Space::offset) {
            return {std::fma(x, float(pitch.x), float(p.remainder.x)),
                    std::fma(y, float(pitch.y), float(p.remainder.y)),
                    std::fma(z, float(pitch.z), float(p.remainder.z))};
        }
        const auto row = [&](fly::F4 a) {
            return std::fma(z, a.z, std::fma(y, a.y, std::fma(x, a.x, a.w)));
        };
        return {row(right), row(forward), row(up)};
    }
};
} // namespace local
