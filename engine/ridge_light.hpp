#pragma once
#include "patches.hpp"
#include "outcrops.hpp"
#include "ridge_frame.hpp"

namespace fly {
// Two sun-space receiver windows, fixed in world coordinates between
// updates. Each caster list includes off-camera terrain.
struct RidgeLight {
    // The guard on all four sides belongs to the page. A 2 x 2 footprint
    // stays local even where the physical backing wraps.
    static constexpr int edge = 4, side = 320 + 2, count = 2;
    static constexpr int packetCapacity = 4096;
    static constexpr int storageCount = 3 * maxPatches + count * packetCapacity;
    struct Page {
        int x{}, y{}, z{};
        bool valid{}, empty{};
    };

    Image depth;
    Pass host, detail;
    Page pages[count][edge][edge]{};
    V3 direction{};
    bool initialized{};

    void create(const Gpu &gpu, const Outcrops &outcrop, Binding heights, Binding patches,
                Binding lake, Binding grades);
    bool update(VkCommandBuffer cmd, uint32_t frame, const Terrain &field, const Tiles &tiles,
                const Camera &camera, double aspect, V3 sun, Outcrops &outcrop, Buffer &instances,
                const Buffer &indices, RidgeFrame &projection);
};
} // namespace fly
