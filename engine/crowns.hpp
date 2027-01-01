#pragma once
#include "regions.hpp"
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace fly {
// Canopy envelopes detected in the surface survey. Offsets from UTM 32N
// E382000 N6846000 (Olden local +2800,+1000) are (code + .5) / 16 m.
// Height above ground is height / 6 m, plan radius is radius / 32 m.
struct Crown {
    uint16_t x, y;
    uint8_t height, radius;
};

static_assert(sizeof(Crown) == 6);

// Sorted in 128 m terrain pages, west to east, then south to north.
std::vector<Crown> readCrowns();

constexpr uint32_t crownPageId(Crown c) {
    return ((c.x + 2800 * 16) >> 11) + 320 * ((c.y + 1000 * 16) >> 11);
}

// Binary search the sorted array returned by readCrowns(). An absent page
// yields an empty span. The caller retains ownership of the backing array.
std::span<const Crown> crownPage(std::span<const Crown> all, uint32_t page);

struct Terrain;
struct Survey;

// Page coordinates start in the southwest corner of one 40960 m island.
// The return value counts records written. Their x and y are local to the
// page and use the same (code + .5)/16 metre quantization as the survey.
// Pass validated lanes::read() and readCrowns() arrays to supply exclusions
// and to keep the measured canopy in its footprint. Missing surveys yield 0.
inline constexpr std::size_t crownCapacity = 4096;
std::size_t fillCrowns(std::span<Crown> out, const Terrain &field, const Survey &survey,
                       Region region, uint32_t page, std::span<const uint32_t> laneWords = {},
                       std::span<const Crown> observed = {});
// Decode the template library once during setup, before asking a worker
// for pages. Later generation does not allocate and is safe on different
// threads with independent output buffers and immutable input views.
void warmCrowns();

// std430 uvec2. The exact 1/512 m codes for (c + .5)/16 are 32*c+16.
// The two free nibbles store species and leaf optics, as in stem.glsl.
// The two constant midpoint bits carry a 5 m support correction. Restore
// both before any spatial operation or seed calculation. Size contains
// the 2.5 m support height in terrain codes, tree height and radius.
struct alignas(8) PackedCrown {
    uint32_t site, size;

    static constexpr uint32_t middle = 0x00100010u;

    constexpr uint32_t xy() const {
        return (site & 0xffe0ffe0u) | middle;
    }

    constexpr uint32_t kind() const {
        return site & 3u;
    }
};

static_assert(sizeof(PackedCrown) == 8);

struct CrownRange {
    static constexpr int morphReach = 64; // metres, shared by culling and billboard placement
    uint32_t count{};
    float minZ{}, maxZ{-1};
};

// Fused generation and packing for rendering. Omit roots at or below
// 2 cm above the water plane. Bounds include crown motion and quantization.
CrownRange fillCrownPage(std::span<PackedCrown> out, const Terrain &field, const Survey &survey,
                         Region region, uint32_t page, std::span<const uint32_t> laneWords = {},
                         std::span<const Crown> observed = {});
} // namespace fly
