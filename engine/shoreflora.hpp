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
// At 70 m the two smallest grids can cover 17.5 and 8.75 tile
// spans. The rest retain the usual bound of 5.5. Enclose each
// intersected tile in the disc enlarged by sqrt(2) tile spans.
inline constexpr uint32_t maxGroups = 2080;
inline constexpr uint32_t candidates = 64;
// In cell pitches the corresponding radii are 140, 70 and 44.
// Each cell emits at most one object. Include the static bank jobs.
inline constexpr uint32_t maxInstances = 105216 + chartLimit;
inline constexpr uint32_t jobLimit = (maxGroups + (chartLimit + 63) / 64 + 31) & ~31u;
// All shoots lie within 16 m of the 70 m sightline projected onto XY.
// Enlarge the capsule by the diagonal of each cell and count area in
// cell pitches at .5, 1 and 2 m. At most eight groups of four shoots
// per plant. No LOD cutoff by allocation order, even at full zoom.
inline constexpr uint32_t shootBatches = 163840 - 5;
static_assert(shootBatches >= (12865 + 3392 + 939) * 8);
inline constexpr VkDeviceSize firstInstanceByte = 64 + 655360;
inline constexpr VkDeviceSize streamLength = firstInstanceByte + maxInstances * 32;
inline constexpr VkDeviceSize streamStride = 655360 + 256 + maxInstances * 32;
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
                bool *nearby = nullptr, bool heath = false);
} // namespace shore

struct ShoreFlora {
    Buffer geometry, groups, stream, twigs, banks;
    std::shared_ptr<const shore::Chart> chart;
    Image canopy;
    Pass place, contact, stone, shrub, shoots, mask;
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
