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
    static constexpr VkDeviceSize header = 160;
    static constexpr VkDeviceSize payloadBytes = 18u << 20;
    Image charts;
    Buffer stream, indices, pages;
    std::shared_ptr<joint::Exposure> exposure;
    Pass cut, finish, dice;
    std::array<Command, bins + 1> commands{};
    float pitch{};
    std::array<uint32_t, 16> directory{};
    void setup(const Gpu &, const Terrain &, const Survey *, const ContactLakes *);
    void create(const Gpu &, Binding, Binding, Binding, Binding);
    void prepare(VkCommandBuffer, uint32_t, const void *, uint32_t count, uint32_t offset,
                 uint32_t indexCount);
    void draw(VkCommandBuffer, uint32_t, const void *, const Pass *alternate = nullptr) const;
};
} // namespace fly
