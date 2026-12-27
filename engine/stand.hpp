#pragma once
#include "bough_atlas.hpp"
#include "height_mesh.hpp"
#include "pass.hpp"
#include <array>

namespace fly {

// The forest and its selection stream stay resident. Each crown belongs
// to one template and can contribute to two adjacent levels at a time.
struct Stand {
    static constexpr int models = branches::speciesCount * branches::variants;
    static constexpr int draws = models * branches::levels;

    struct Batch {
        VkDrawIndexedIndirectCommand command;
        uint32_t first;
    };

    static_assert(sizeof(Batch) == 24);
    std::array<Batch, draws + 1> batches{};
    Buffer trees, geometry, stream;
    VkDeviceSize indexOffset{}, stride{};
    uint32_t count{};
    bool multi{};
    Image strips;
    BoughAtlas atlas;
    Pass select, prefix, emit, branchesPass, canopy;

    struct {
        F4 pixel, origin;
    } params{};

    struct Tree {
        uint32_t xy, shape;
        float base;
        uint32_t seed;
    };

    // Hand the transient CPU measurements to static lighting, then release.
    std::vector<Tree> create(const Gpu &gpu, Binding scene, Binding shadow, Raster raster,
                             VkExtent2D size, const HeightMesh &ground,
                             std::span<const uint8_t> data);
    void prepare(VkCommandBuffer cmd, uint32_t frame) const;
    void draw(VkCommandBuffer cmd, uint32_t frame) const;
};
} // namespace fly
