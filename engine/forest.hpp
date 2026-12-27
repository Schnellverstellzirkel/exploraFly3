#pragma once
#include "bough_atlas.hpp"
#include "branches.hpp"
#include "forest_floor.hpp"
#include "sprigs.hpp"
#include "frames.hpp"
#include "terrain.hpp"
#include "visibility.hpp"
#include <array>
#include <vector>

namespace fly {
struct Uniforms;

// Near geometry and distant branch projections share the same root records.
struct Forest {
    struct Group {
        uint32_t first, key;
    };

    static_assert(sizeof(Group) == 8);
    static constexpr int models = branches::speciesCount * branches::variants * branches::levels;
    static constexpr int batch = 32;
    static constexpr int liveLimit = 65536;
    static constexpr uint32_t plateLimit = 3072;

    struct Close {
        Group g;
        float dist, normDist, baseLimit;
        int baseModel;
        float canopyGap;
    };

    struct VisiblePage {
        uint32_t id;
        float ax, ay, d2, maxD2;
    };

    struct Packet {
        PageEye relative;
        F4 pixel;   // {1/width, 1/height, 1/focal, range}
        F4 lod;     // {scale, fadeFraction, minFadeMeters, ditherPhase}
        F4 meshLod; // {lod0Ratio, lod1Ratio, lodFadeStartRatio, baseLimitMin}
    };

    Packet projection{};
    struct Stats {
        uint32_t pages{}, candidates{}, meshes{}, groups{}, draws{}, plates{}, selected{};
        float lodScale{1.f};
        bool budgetClamped{};
        ForestPages::Update stream{};
    } stats;

    std::unique_ptr<ForestPages> woodland;
    const Terrain *terrain{};
    std::array<branches::Draw, models> modelsByType{};
    std::vector<Close> close;
    std::vector<VisiblePage> visiblePages;
    std::vector<float> cutoffScratch;
    std::vector<uint32_t> closeOrder;
    Buffer stems, groups, geometry, roots;
    VkDeviceSize plateOffset{};
    VkDeviceSize indexOffset{}, batchOffset{}, stride{};
    Image atlas;
    BoughAtlas crowns;
    Pass canopy, boughs, projectShade, rooted;
    Sprigs sprigs;
    Image grove;
    ForestFloor substrate;
    Buffer casters;
    static constexpr uint32_t groveResolution = 2048;
    static constexpr uint32_t maxGroveGroups = 256 * (crownCapacity / batch);
    static constexpr VkDeviceSize groveStride = maxGroveGroups * sizeof(Group);
    static_assert(groveStride % 256 == 0);
    Point lastCentre{};
    V3 lastSun{};
    int lastTier{-1};
    bool cached{};
    uint32_t ditherFrame{};
    bool prepare(VkCommandBuffer cmd, uint32_t frame, const Camera &camera, Uniforms &view,
                 bool enabled, const Point *aircraft = nullptr);
    void create(const Gpu &gpu, const Terrain &field, Binding scene, const Image &shadow,
                const Image &cloudShade, const Image &scatter, const Image &through,
                const Image &cloudLayer, Survey &&cover, const Image &ground);
    bool drawCanopy(VkCommandBuffer cmd, uint32_t frame, Image &hdr, Image &depth);
    bool drawBranches(VkCommandBuffer cmd, uint32_t frame, const Camera &camera, Image &hdr,
                      Image &depth, const ContactLakes &lakes, bool clear);
};
} // namespace fly
