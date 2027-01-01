#pragma once
#include "camera.hpp"
#include "pass.hpp"
#include "terrain.hpp"
#include <array>

namespace fly {
namespace tufts {
// One 32-byte draw header plus a 32-byte record per basal shoot.
// The complete storage range is 3 MiB, aligned for dynamic offsets.
inline constexpr uint32_t capacity = 98303;
inline constexpr VkDeviceSize stride = 32 + capacity * 32;

struct Limits {
    F4 screen; // sample radius, square focal density, pitch per m, half grid count
};

struct Work {
    Limits params{};
    uint32_t side{};
    bool alpine{};
};

Work select(const Terrain &field, const Camera &camera, VkExtent2D size);
} // namespace tufts

struct Tufts {
    Buffer indices, stream;
    Pass place, leaves, alpine;
    std::array<tufts::Work, framesInFlight> work{};

    void create(const Gpu &gpu, Binding scene, const Terrain &field, const Image &ground,
                const Image &lakeMask, const Image &vegetation, const Image &regionalCover,
                const Image &grass, const Image &strata, const Buffer &grades,
                const Image &climate, const Image &shadow, const Image &clouds,
                const Image &plots, const Buffer &lanes, const Image &aircraftMap,
                const Image &scatter, const Image &through, const Buffer &villages, Binding grove,
                Binding bed, Binding shadowDetail, Binding branchShadow);
    bool prepare(VkCommandBuffer cmd, uint32_t frame, const Terrain &field, const Camera &camera,
                 VkExtent2D size);
    void draw(VkCommandBuffer cmd, uint32_t frame, Image &hdr, Image &depth) const;
};
} // namespace fly
