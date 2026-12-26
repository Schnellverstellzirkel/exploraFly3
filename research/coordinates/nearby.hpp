#pragma once
#include "layers.hpp"

// A permutation of the layer address for frequent local queries. The general
// decoder is always available. This representation has the same point set.
namespace points::nearby {
using std::uint64_t;

struct Words {
    uint32_t x, y, z;
};

static_assert(sizeof(Words) == 12);
constexpr uint32_t xm = (1u << 24) - 1, zm = (1u << 26) - 1;
constexpr uint64_t columns = layers::nx / 8, tiers = layers::nz / 16;
constexpr uint64_t rows = layers::ny * layers::xy_count;
static_assert(layers::nx % 8 == 0 && layers::nz % 16 == 0 &&
              columns * tiers * rows <= (uint64_t{1} << 46));

// X and Z get their low 24 and 26 bits. Use all 46 remaining bits for
// Y + row_count * (high_X + column_count * high_Z).
inline Words permute(layers::Address p) {
    const auto i = layers::indices(layers::block_origin(p.block), layers::payload(p));
    const auto x = uint64_t(i.x + layers::bias.x), y = uint64_t(i.y + layers::bias.y);
    const auto z = uint64_t(i.z + layers::bias.z);
    const auto m = y + rows * ((x >> 24) + columns * (z >> 26));
    return {(uint32_t(x) & xm) | (uint32_t(m >> 32) << 24), uint32_t(m),
            (uint32_t(z) & zm) | (uint32_t(m >> 40) << 26)};
}

inline Index absolute(Words p) {
    const auto m = uint64_t(p.y) | (uint64_t(p.x >> 24) << 32) | (uint64_t(p.z >> 26) << 40);
    const auto high = m / rows;
    return {int64_t(((high % columns) << 24) | (p.x & xm)) - layers::bias.x,
            int64_t(m % rows) - layers::bias.y,
            int64_t(((high / columns) << 26) | (p.z & zm)) - layers::bias.z};
}

// Only for points known to be inside the box by at least 1 m and within
// (869, 193025, 2840) m of the reference on the respective axes. Do not
// infer proximity from the wrapped result. Use absolute() otherwise.
struct Window {
    uint32_t cutx, cutz;
    Words anchor;
    Local remainder;

    uint32_t row(Words p) const {
        // The aligned interval below the cut belongs to the next period.
        // Remove its carry from the mixed Y word for each wrapped axis.
        return p.y - uint32_t((p.x & xm) < cutx) * uint32_t(rows) -
               uint32_t((p.z & zm) < cutz) * uint32_t(rows * columns);
    }

    explicit Window(Point ref) {
        const auto address = layers::store(ref);
        remainder = narrow(layers::restore(address) - ref);
        anchor = permute(address);
        cutx = (anchor.x + (1u << 23)) & xm;
        cutz = (anchor.z + (1u << 25)) & zm;
    }

    // Aligned integer differences. Extra low zeros allow arithmetic in
    // unsigned words before reinterpreting the result as signed.
    XYZ<int32_t> scaled(Words p) const {
        const auto dx = 2u * (p.x - anchor.x) + (p.y & 1u) - (anchor.y & 1u);
        return {signed_bits(dx << 7), signed_bits(row(p) - row(anchor)),
                signed_bits((p.z - anchor.z) << 6)};
    }

    Local delta(Words p) const {
        const auto v = scaled(p);
        return {std::fma(float(v.x), float(layers::a * 0x1p-41), remainder.x),
                std::fma(float(v.y), float(layers::b * 0x1p-33), remainder.y),
                std::fma(float(v.z), float(layers::c * 0x1p-39), remainder.z)};
    }
};
} // namespace points::nearby
