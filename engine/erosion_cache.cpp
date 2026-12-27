#include "erosion_cache.hpp"

namespace fly::erosion {
void Cache::create(const Gpu &gpu, const Image &heights, const Image &lakes, const Image &climate,
                   const Buffer &grades) {
    atlas.create(gpu, {side, side}, VK_FORMAT_R8G8B8A8_UNORM,
                 VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1, 1, 2);
    // Retain the outer ring's vertex elevations for ground attachments.
    ground.create(gpu, {side, side}, VK_FORMAT_R32_SFLOAT,
                  VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    capture.compute(gpu, "erosion_cache.comp",
                    {texture(heights, gpu.linear), texture(lakes, gpu.linear), output(atlas),
                     texture(climate, gpu.linear), storage(grades), output(ground)},
                    sizeof(GridFrame));
}

bool Cache::update(VkCommandBuffer cmd, const GridFrame &grid, float clearance2) {
    // The outermost level has four texels per survey interval. The
    // half-cell filter apron leaves several metres beyond the final fade.
    constexpr float radius = float(side * gridStep / 8.);
    if (previous.z != 0 && (clearance2 >= radius * radius ||
                            (previous.x == grid.anchor.x && previous.y == grid.anchor.y))) {
        return false;
    }
    static_assert(side % 8 == 0 && (side & (side - 1)) == 0);
    // The shader needs the whole-cell anchor shift instead of the eye offset.
    // A cold cache and teleports force complete replacement.
    GridFrame shift = grid;
    shift.eye.x = previous.z ? std::clamp(grid.anchor.x - previous.x, -float(side), float(side))
                             : float(side);
    shift.eye.y = std::clamp(grid.anchor.y - previous.y, -float(side), float(side));
    atlas.transition(cmd, storeOnly);
    ground.transition(cmd, storeOnly);
    capture.bind(cmd, 0, &shift);
    vkCmdDispatch(cmd, side / 8, side / 8, 2);
    atlas.transition(cmd, sampled);
    ground.transition(cmd, sampled);
    previous = grid.anchor;
    return true;
}
} // namespace fly::erosion
