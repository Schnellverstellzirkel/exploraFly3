#pragma once
#include "frames.hpp"
#include "sky.hpp"
#include "waves.hpp"
#include "waterfield.hpp"
#include "shadow.hpp"
#include "relief.hpp"
#include "erosion_cache.hpp"
#include "strata_cache.hpp"
#include "lakes.hpp"
#include "contact.lakes.hpp"
#include "aircraft.hpp"
#include "wingmist.hpp"
#include "camera_pipeline.hpp"
#include "clouds.hpp"
#include "villages.hpp"
#include "forest.hpp"
#include "shoreflora.hpp"
#include "tufts.hpp"
#include "understorey.hpp"

namespace fly {
// Render a half-resolution mirror. Round to whole workgroups
// and keep the same allocation across small window size changes.
inline VkExtent2D mirrorSize(VkExtent2D size) {
    return {(size.width + 15) / 16 * 8, (size.height + 15) / 16 * 8};
}

struct Scene {
    Camera camera{{7200., 9690., 680.}, orientation(rad(-66), rad(-12)), rad(53)};
    Light light{orientation(rad(238), rad(25)).forward, 12};
    double density = 168;
    double time{};
    bool surfaceMask{};
    AirView aircraft;
    Weather weather;
    bool temporal = true;
    // At 10 m above open water. Phase is an optional additional gust displacement.
    water::Breeze wind{};
    V3 gustOffset{};
    Sensor sensor;
};

struct Renderer : CameraPipeline {
    Sky sky;
    Receiver waterSky;
    Clouds clouds;
    Villages villages;
    Forest forest;
    ShoreFlora shore;
    Tufts tufts;
    Understorey understorey;
    Aircraft aircraft;
    WingMist wingMist;
    Relief relief;
    erosion::Cache erosionCache;
    StrataCache strataCache;
    Shadow shadow;
    water::Waves waves;
    water::Filters filters;
    water::Basins basins;
    std::array<F4, water::bands> waveInfo{};
    struct TerrainAir {
        static constexpr uint32_t layers = 7, bearings = 8;
        using Flux = std::array<F4, 4>;
        Image boundary, sectors, incident;
        Pass surface, integrate, gather;
        void create(const Gpu &gpu, const Renderer &renderer);
        void update(VkCommandBuffer cmd, uint32_t frame, const Sky &sky, float sunZ);
    } terrainAir;
    Image scatter, through, mirrorZ, mirror;
    Mip mirrorMips[4];
    Image panorama;
    Mip probeMips[4];
    Pass surround, rearWorld;
    Image lakeMask;
    std::vector<Lake> lakes;
    ContactLakes contactLakes;
    Image crestZ, rock, climate, depth;
    Image vegetation, regionalCover, grass, paint, plots, strata, talus;
    Buffer laneTable;
    Pass crests, mist, reflection, shade, display;
    Pass landClassify, landSky, landWater, landTerrain, landFoliage;
    Buffer landIndirect, landTiles;

    // Each of the two disjoint background pairs shares a range. A
    // foreground tile can coexist with any background.
    static constexpr VkDeviceSize tileBytes(uint32_t capacity) {
        return VkDeviceSize(3) * capacity * 3 * sizeof(uint32_t);
    }
    uint32_t landTileCapacity{};
    VkDeviceSize landIndirectStride{}, landTileStride{};
    Buffer uniforms;
    void create(const Gpu &gpu, const Terrain &field, VkExtent2D size);
    int record(VkCommandBuffer cmd, uint32_t frame, const Terrain &field, const Scene &state,
               Frame *timer = nullptr);
};
} // namespace fly
