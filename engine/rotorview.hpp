#pragma once
#include "pass.hpp"
#include "wyvern.hpp"

namespace fly {
// Finite-exposure replacement for the two moving blade rows. The spinner
// shells remain part of the ordinary opaque aircraft draw.
struct RotorView {
    Image sections;
    Pass colour, caster;
    F4 shape{};
    uint32_t shadowHeight{};

    void create(const Gpu &gpu, const wyvern::Model &mesh, Binding scene, const Image &sky,
                const Image &shadow, const Image &map, const Image &cloudShade = {},
                const Image &surround = {});
    // Same 128-byte aircraft push block and current rendering scope as the hull.
    void draw(VkCommandBuffer cmd, uint32_t frame, const void *parameters, uint32_t height) const;
    void cast(VkCommandBuffer cmd, uint32_t frame, const void *parameters) const;
};
} // namespace fly
