#pragma once
#include "pass.hpp"
#include "cliff_exposure.hpp"
#include <memory>
#include <array>

namespace fly {
// Bounded shared scratch for primary, water and rear views. A producer
// closes the indirect stream before the render pass starts.
struct Outcrops {
    using Command = VkDrawIndexedIndirectCommand;
    static constexpr int bins = 6;
    static constexpr uint32_t capacity = 262144;
    Image charts;
    Buffer stream, indices, strengths;
    std::shared_ptr<joint::Exposure> exposure;
    Pass cut, finish, dice;
    std::array<Command, bins + 1> commands{};
    float pitch{};
    void create(const Gpu &, const Terrain &, const Survey *, const ContactLakes *, Binding,
                Binding, Binding, Binding);
    void prepare(VkCommandBuffer, uint32_t, const void *, uint32_t count, uint32_t offset,
                 uint32_t indexCount);
    void draw(VkCommandBuffer, uint32_t, const void *) const;
};
} // namespace fly
