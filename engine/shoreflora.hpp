#pragma once
#include "pass.hpp"
#include "patches.hpp"
#include "visibility.hpp"
#include "shoreflora_chart.hpp"
#include <array>
#include <memory>

namespace fly {
struct Outcrops;
namespace shore {
// R <= 5.5 tile spans. At each of the six scales the union of selected
// tiles fits inside a disc of radius (5.5 + sqrt(2)) tile spans. Even
// with every tile admitted, 6 * 151 workgroups fit this storage.
inline constexpr uint32_t maxGroups = 928;
inline constexpr uint32_t candidates = 64;
// Every emitting point lies in the 44-pitch circle (.4 * 110).
// Its complete cell lies in the 45.42-pitch circle, area < 6500.
// Each lane writes either one stone, one plant, or nothing.
// Each additional job reads at most 64 blocks from the immutable chart.
inline constexpr uint32_t maxInstances = 6 * 6500 + chartLimit;
inline constexpr uint32_t jobLimit = (maxGroups + (chartLimit + 63) / 64 + 31) & ~31u;
inline constexpr VkDeviceSize firstInstanceByte = 64;
inline constexpr VkDeviceSize streamLength = firstInstanceByte + maxInstances * 32;
inline constexpr VkDeviceSize streamStride = 256 + maxInstances * 32;
static_assert(streamStride % 256 == 0 && streamLength <= streamStride);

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
                double density, Parameters &params, std::span<Group, maxGroups> groups,
                bool *nearby = nullptr);
} // namespace shore

struct ShoreFlora {
    Buffer geometry, groups, stream, twigs, banks;
    std::shared_ptr<const shore::Chart> chart;
    Image canopy;
    Pass place, contact, stone, shrub, mask;
    bool hasPlots{}, hasBuildings{}, heath{};
    V3 slip{};
    std::array<shore::Parameters, framesInFlight> params{};
    std::array<uint32_t, framesInFlight> counts{};
    std::array<bool, framesInFlight> nearby{};

    void settle(const Terrain &field, ContactLakes &lakes, const Survey &land);
    void create(const Gpu &gpu, Binding scene, const Image &heights, const Image &lakeMask,
                const Image &vegetation, const Image &rock, const Image &climate,
                const Image &shadow, const Image &clouds, const Image &scatter,
                const Image &through, const Image &depth, const Buffer &lanes, const Buffer &grades,
                const Image &grass, const Image *branchAtlas = nullptr,
                const Image *plots = nullptr, const Buffer *villageCover = nullptr,
                const Image *cloudView = nullptr, const Image *crests = nullptr,
                const Image *strata = nullptr, const Outcrops *outcrops = nullptr);

    // Prepare may overlap work before land. Draw immediately after land
    // while depth still contains only the terrain. Use the jittered camera.
    uint32_t prepare(VkCommandBuffer cmd, uint32_t frame, const Terrain &field, const Tiles &tiles,
                     const Camera &camera, VkExtent2D size, double density);
    void draw(VkCommandBuffer cmd, uint32_t frame, Image &hdr, Image &depth);
};
} // namespace fly
