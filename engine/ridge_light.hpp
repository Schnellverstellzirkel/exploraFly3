#pragma once
#include "patches.hpp"
#include "outcrops.hpp"
#include "ridge_frame.hpp"

namespace fly {
// Two sun-space receiver windows, fixed in world coordinates between
// updates. Each caster list includes off-camera terrain.
struct RidgeLight {
    static constexpr int side = 1280, packetCapacity = 4096, count = 2;
    static constexpr int storageCount = 3 * maxPatches + count * packetCapacity;
    struct Page {
        Point centre{};
        bool valid{};
    };

    Image depth;
    Pass host, detail;
    Page pages[count]{};
    V3 direction{};
    bool initialized{};

    void create(const Gpu &gpu, const Outcrops &outcrop, Binding heights, Binding patches,
                Binding lake, Binding grades);
    bool update(VkCommandBuffer cmd, uint32_t frame, const Terrain &field, const Tiles &tiles,
                const Camera &camera, double density, V3 sun, Outcrops &outcrop, Buffer &instances,
                const Buffer &indices, RidgeFrame &projection);
};
} // namespace fly
