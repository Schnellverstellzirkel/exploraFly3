#pragma once
#include "pass.hpp"
#include "patches.hpp"
#include "visibility.hpp"
#include <array>

namespace fly {
namespace shore {
// R <= 5.5 tile spans. At each of the six scales the union of selected
// tiles fits inside a disc of radius (5.5 + sqrt(2)) tile spans. Even
// with every candidate accepted, 6 * 151 workgroups fit this storage.
inline constexpr uint32_t maxGroups = 1024;
inline constexpr uint32_t candidates = 64;
inline constexpr uint32_t maxInstances = maxGroups * candidates;
inline constexpr VkDeviceSize streamStride = 256 + maxInstances * 32;

struct Group {
    uint32_t origin, level;
};

static_assert(sizeof(Group) == 8);

struct Parameters {
    PageEye eye;
    F4 limits;
};

static_assert(sizeof(Parameters) == 32);

uint32_t select(const Terrain &field, const Tiles &tiles, const Camera &camera, VkExtent2D size,
                double density, Parameters &params, std::span<Group, maxGroups> groups);
} // namespace shore

struct ShoreFlora {
    Buffer geometry, groups, stream;
    Pass place, contact, stone;
    std::array<shore::Parameters, framesInFlight> params{};
    std::array<uint32_t, framesInFlight> counts{};

    void create(const Gpu &gpu, Binding scene, const Image &heights, const Image &lakeMask,
                const Image &vegetation, const Image &rock, const Image &climate,
                const Image &shadow, const Image &clouds, const Image &scatter,
                const Image &through, const Image &depth, const Buffer &lanes);

    // Prepare may overlap work before land. Draw immediately after land
    // while depth still contains only the terrain. Use the jittered camera.
    uint32_t prepare(VkCommandBuffer cmd, uint32_t frame, const Terrain &field, const Tiles &tiles,
                     const Camera &camera, VkExtent2D size, double density);
    void draw(VkCommandBuffer cmd, uint32_t frame, Image &hdr, Image &depth) const;
};
} // namespace fly
