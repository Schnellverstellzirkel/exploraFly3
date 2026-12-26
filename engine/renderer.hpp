#pragma once
#include "frames.hpp"
#include "sky.hpp"
#include "waves.hpp"
#include "waterfield.hpp"
#include "shadow.hpp"
#include "relief.hpp"
#include "erosion_cache.hpp"
#include "lakes.hpp"
#include "contact.lakes.hpp"
#include "aircraft.hpp"
#include "optics.hpp"
#include "clouds.hpp"
#include "villages.hpp"
#include "forest.hpp"
#include "shoreflora.hpp"
#include "tufts.hpp"

namespace fly {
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

struct Renderer {
    Sky sky;
    Receiver waterSky;
    Clouds clouds;
    Villages villages;
    Forest forest;
    ShoreFlora shore;
    Tufts tufts;
    Aircraft aircraft;
    Relief relief;
    erosion::Cache erosionCache;
    Shadow shadow;
    water::Waves waves;
    water::Filters filters;
    water::Basins basins;
    std::array<F4, water::bands> waveInfo{};
    Image scatter, through, mirrorZ, mirror;
    Mip mirrorMips[4];
    Image panorama;
    Mip probeMips[4];
    Pass surround, rearWorld;
    Image lakeMask;
    std::vector<Lake> lakes;
    ContactLakes contactLakes;
    Image crestZ, rock, climate, depth, hdr, final;
    Image vegetation, regionalCover, grass, paint, plots, strata, talus;
    Buffer laneTable;
    Pass crests, mist, reflection, shade, display;
    Buffer uniforms;
    Optics optics;

    // The compressed picture has its own sampling lattice. Keep square
    // pixels at arbitrary aspect ratios and never magnify a smaller source.
    static constexpr VkExtent2D captureExtent(VkExtent2D image) {
        constexpr unsigned lines = 1080;
        if (image.height <= lines) {
            return image;
        }
        unsigned width =
            unsigned((uint64_t(image.width) * (lines / 2) + image.height / 2) / image.height);
        return {std::min(image.width, std::max(2u, width * 2)), lines};
    }

    Image recording[2];
    Pass footage[2], playback[2];
    bool predicting{};
    void create(const Gpu &gpu, const Terrain &field, VkExtent2D size);
    int record(VkCommandBuffer cmd, uint32_t frame, const Terrain &field, const Scene &state,
               Frame *timer = nullptr);
};
} // namespace fly
