#pragma once
#include "ground_flora.hpp"
#include "pass.hpp"
#include "space.hpp"

namespace fly {
struct Understorey {
    // At most 22 x 22 ground cells. In each of the 16 strata of a cell
    // there are two dwarf shrub sites and a single site of each other form.
    static constexpr uint32_t side = 22;
    static constexpr uint32_t sites = side * side * 16;
    static constexpr VkDeviceSize stride = 1024 * 1024;

    struct Record {
        VkDrawIndexedIndirectCommand draw;
        uint32_t start, firstVertex, step;
        float radius;
        uint32_t end, hidden, pad;
        VkDrawIndirectCommand footprint;
        VkDrawIndexedIndirectCommand all;
        uint32_t reserved[3];
    };

    static_assert(sizeof(Record) == 96);
    static_assert(sizeof(Record) * undergrowth::kinds + 4 * sites * 32 <= stride);

    Buffer geometry, stream;
    VkDeviceSize indexOffset{};
    std::array<Record, undergrowth::kinds> commands{};
    Pass place, plants, integrate, sun;
    Image shade, direct;
    static constexpr int lightSide = 1536;

    void project(struct Uniforms &data, Point eye) const;
    void create(const Gpu &gpu, Binding scene, const Image &ground, const Image &lakeMask,
                const Image &climate, const Image &grove, const Image &grass, Binding influence,
                const Buffer &lanes, const Buffer &villages);
    void prepare(VkCommandBuffer cmd, uint32_t frame, float focal);
    void emit(VkCommandBuffer cmd, uint32_t frame, const Pass &pass, VkDeviceSize offset) const;
    void draw(VkCommandBuffer cmd, uint32_t frame, Image &hdr, Image &depth, bool clear) const;
};
} // namespace fly
