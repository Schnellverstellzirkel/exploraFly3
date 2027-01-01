#include "strata_cache.hpp"
#include <algorithm>
#include <cstdint>

namespace fly {
namespace {
constexpr Use readControls{VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                           VK_ACCESS_2_SHADER_STORAGE_READ_BIT};
struct Sweep {
    GridFrame grid;
    int32_t x, y, width, height;
};
} // namespace

void StrataCache::create(const Gpu &gpu, const Image &heights, const Buffer &grades, bool active) {
    // A window 5.12 km across occupies 16 MiB. Other regions keep a
    // single addressable texel and always take the direct path.
    constexpr uint32_t side = 2048;
    static_assert((side & (side - 1)) == 0);
    uint32_t n = active ? side : 1;
    field.create(gpu, {n, n}, VK_FORMAT_R32_UINT, VK_IMAGE_USAGE_STORAGE_BIT);
    if (active) {
        decode.compute(gpu, "strata_cache.comp",
                       {texture(heights, gpu.linear), storage(grades), output(field)},
                       sizeof(Sweep));
    }
}

bool StrataCache::update(VkCommandBuffer cmd, const GridFrame &grid) {
    if (!decode.pipeline) {
        if (!field.use.stage) {
            field.transition(cmd, readControls);
        }
        return false;
    }
    // A survey cell spans four controls. Snap to whole cells, so the
    // two-by-two decode leaves no partially written blocks on a shift.
    const int size = field.extent.width;
    const int left = 4 * int(grid.anchor.x) - size / 2;
    const int bottom = 4 * int(grid.anchor.y) - size / 2;
    const int dx = field.use.stage ? std::clamp(left - x, -size, size) : size;
    const int dy = std::clamp(bottom - y, -size, size);
    if (dx == 0 && dy == 0) {
        return false;
    }
    field.transition(cmd, storeOnly);
    auto emit = [&](int sx, int sy, int width, int height) {
        if (!width || !height) {
            return;
        }
        Sweep s{grid, sx, sy, width, height};
        decode.bind(cmd, 0, &s);
        vkCmdDispatch(cmd, (width + 15) / 16, (height + 15) / 16, 1);
    };
    // Two disjoint rectangles, even for simultaneous motion on both axes.
    emit(dx > 0 ? left + size - dx : left, bottom, std::abs(dx), size);
    emit(left + std::max(0, -dx), dy > 0 ? bottom + size - dy : bottom, size - std::abs(dx),
         std::abs(dy));
    field.transition(cmd, readControls);
    x = left;
    y = bottom;
    return true;
}
} // namespace fly
