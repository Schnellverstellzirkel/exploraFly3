#pragma once
#include "bough_atlas.hpp"
#include "branches.hpp"
#include "forest_pages.hpp"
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

    struct Close {
        Group g;
        int model;
    };

    struct Packet {
        PageEye relative;
        F4 pixel;
    };

    struct Stats {
        uint32_t pages{}, candidates{}, meshes{}, groups{}, draws{};
        ForestPages::Update stream{};
    } stats;

    std::unique_ptr<ForestPages> woodland;
    std::array<branches::Draw, models> modelsByType{};
    std::vector<Close> close;
    Buffer stems, groups, geometry;
    VkDeviceSize indexOffset{}, batchOffset{}, stride{};
    Image atlas;
    BoughAtlas crowns;
    Pass canopy, boughs, projectShade;
    Image grove;
    Buffer casters;
    static constexpr VkDeviceSize groveStride = 64 * (crownCapacity / batch) * sizeof(Group);
    Point lastCentre{};
    V3 lastSun{};
    bool cached{};
    bool prepare(VkCommandBuffer cmd, uint32_t frame, const Camera &camera, Uniforms &view,
                 bool enabled);
    void create(const Gpu &gpu, const Terrain &field, Binding scene, const Image &shadow,
                const Image &cloudShade, const Image &scatter, const Image &through,
                const Image &cloudLayer, Survey &&cover);
    uint32_t draw(VkCommandBuffer cmd, uint32_t frame, const Camera &camera, Image &hdr,
                  Image &depth, const ContactLakes &lakes);
};
} // namespace fly
