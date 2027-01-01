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
    Buffer trees, geometry, stream, stems;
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

        // Radius uses at most 14 bits. Use the high bit for a double
        // width position grid centred on the same measured origin.
        static constexpr uint32_t outer = 1u << 31;
        int coordinate(uint32_t code) const {
            int k = int(code & 65535u);
            return shape & outer ? 2 * k - 32768 : k;
        }
        float radius() const { return ((shape & ~outer) >> 16) / 256.f; }
        float height() const { return (shape & 65535) / 256.f; }
        V3 centre() const {
            return {coordinate(xy) / 16., coordinate(xy >> 16) / 16., base + .5 * height()};
        }
    };

    // Hand the transient CPU measurements to static lighting, then release.
    std::vector<Tree> create(const Gpu &gpu, Binding scene, Binding shadow, Raster raster,
                             VkExtent2D size, const HeightMesh &ground, V3 light, F4 plane,
                             std::span<const uint8_t> data, std::span<const uint8_t> region);
    void prepare(VkCommandBuffer cmd, uint32_t frame) const;
    void draw(VkCommandBuffer cmd, uint32_t frame) const;
};
} // namespace fly
