#pragma once
#include "shoreflora_mesh.hpp"
#include "visibility.hpp"
#include <vector>

namespace fly {
struct Terrain;
struct ContactLakes;
struct Survey;

namespace shore {
// Immutable chart coordinates are relative to the SW survey sample.
// Every piece in a stack shares its pivot and scale. Spare bytes in
// the two basis words and the wetness word hold a relative XYZ and
// size for the projecting cap and broken faces, in pivot diameters.
struct Block {
    uint32_t x, y;
    float bed, width;
    uint32_t tangent, normal, seed, shore;

    static V3 unpack(uint32_t q) {
        return {int8_t(q) / 127., int8_t(q >> 8) / 127., int8_t(q >> 16) / 127.};
    }

    Axes axes() const {
        auto n = unit(unpack(normal)), t = unpack(tangent);
        auto u = unit(t - n * dot(t, n));
        return {u, cross(n, u), n};
    }

    V3 offset() const {
        return unpack((tangent >> 24) | ((normal >> 16) & 65280) | ((shore << 8) & 0xff0000u)) *
               width;
    }

    double diameter() const { return (shore & 255) * (width / 255.); }
    V3 base() const { return {(x + .5) / 512., (y + .5) / 512., bed}; }
    V3 root() const { return base() + offset(); }
    int variant() const { return int(seed & 127); }
    double marine() const { return (shore >> 27) / 31.; }
    double wetHeight() const { return ((shore >> 16) & 2047) / 128. - 8.; }
    uint32_t page() const { return (y & 0xffff0000) | (x >> 16); }
};

static_assert(sizeof(Block) == 32);

struct Bank {
    uint32_t key, first, count;
    float low, high;
};

// A 1,100 m diameter view can touch at most four 1,280 m squares.
// Assign their quotas once, shared between collision and the renderer.
inline constexpr int zonePages = 10;
inline constexpr int zoneLimit = 4096;
inline constexpr int chartLimit = 4 * zoneLimit;
inline constexpr double chartRange = 550.;
inline constexpr double blockRadius = 9.;
static_assert(2 * chartRange < zonePages * pageMetres);

struct Chart {
    Library mesh;
    std::vector<Block> blocks;
    std::vector<Bank> banks;
    std::vector<uint32_t> row;
    uint32_t overflow{};

    // Build once before the forest takes ownership of the survey.
    void build(const Terrain &field, const ContactLakes &lakes, const Survey &survey,
               std::span<const uint32_t> roads);
    unsigned gather(Point origin, const Camera &camera, double aspect, double reach,
                    Block *out) const;

    // Bounds are in local metres before chart curvature. No allocation,
    // hash collisions or direct dependence on world origin.
    template <class Visit> void query(V3 lo, V3 hi, Visit visit) const {
        if (row.empty() || hi.x < 0 || hi.y < 0) {
            return;
        }
        auto page = [](double x) { return int(std::clamp(x / pageMetres, 0., 65535.)); };
        int left = page(lo.x), right = page(hi.x);
        int last = std::min(int(row.size()) - 2, page(hi.y));
        for (int j = page(lo.y); j <= last; ++j) {
            auto a = banks.begin() + row[j], b = banks.begin() + row[j + 1];
            if (a == b) {
                continue;
            }
            uint32_t y = uint32_t(j) << 16;
            a = std::lower_bound(a, b, y + left, [](Bank p, uint32_t k) { return p.key < k; });
            for (; a != b && a->key <= y + right; ++a) {
                if (lo.z <= a->high && hi.z >= a->low) {
                    visit(*a, std::span<const Block>(blocks).subspan(a->first, a->count));
                }
            }
        }
    }
};
} // namespace shore
} // namespace fly
