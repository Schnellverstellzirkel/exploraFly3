#pragma once
#include "branches.hpp"
#include "pass.hpp"
#include <array>

namespace fly {
// GPU-resident instances of the terminal shoots. geometry and links
// are immutable. stream is a bounded working set reused across views.
struct Sprigs {
    static constexpr unsigned trees = 64, perTree = 4096, bins = 128, types = 14;
    static constexpr unsigned block = 256, limit = 524288 / block;

    struct Record {
        std::array<VkDrawIndexedIndirectCommand, types> commands{};
        uint32_t histogram[bins]{};
        VkDispatchIndirectCommand emit{0, 1, 1};
        uint32_t live{};
        uint32_t pad[2]{};
    };

    static_assert(sizeof(Record) == 816 && offsetof(Record, emit) == 792);

    Buffer geometry, links, stream;
    Image sections;
    VkDeviceSize firstIndex{};
    Record init;
    std::array<branches::Library::Span, branches::variants * branches::speciesCount> spans;
    Pass choose, publish, visible;
    bool multi{};

    void create(const Gpu &gpu, const branches::Library &plants, Binding scene, Binding stems,
                Binding groups, Binding coarse);
    void prepare(VkCommandBuffer cmd, uint32_t frame, const void *packet, unsigned count,
                 unsigned length);
    void draw(VkCommandBuffer cmd, uint32_t frame, const void *packet) const;
};
} // namespace fly
