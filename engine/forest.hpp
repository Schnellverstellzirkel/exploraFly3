#pragma once
#include "branches.hpp"
#include "crowns.hpp"
#include "frames.hpp"
#include "terrain.hpp"
#include "visibility.hpp"
#include <array>
#include <vector>

namespace fly {
// One page base and one range per contiguous stand. Both analytic crowns
// and close meshes read the same quantized root and measured dimensions.
struct Forest {
    struct Tree {
        uint32_t xy, size;
    };

    struct Page {
        uint32_t first, count;
    };

    struct Group {
        uint32_t first, key;
    };

    static_assert(sizeof(Tree) == 8 && sizeof(Group) == 8);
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
    } stats;

    PageBounds heights;
    int width{}, height{};
    Point origin;
    std::vector<PageBounds> bounds;
    std::vector<Page> pages;
    std::vector<Tree> trees;
    std::array<branches::Draw, models> modelsByType{};
    std::vector<Close> close;
    Buffer stems, groups, geometry;
    VkDeviceSize indexOffset{}, batchOffset{}, stride{};
    Image atlas;
    Pass canopy, boughs;
    void create(const Gpu &gpu, const Terrain &field, Binding scene, const Image &shadow,
                const Image &cloudShade, const Image &scatter, const Image &through,
                const Image &cloudLayer);
    void survey(const Terrain &field);
    uint32_t draw(VkCommandBuffer cmd, uint32_t frame, const Camera &camera, Image &hdr,
                  Image &depth);
};
} // namespace fly
