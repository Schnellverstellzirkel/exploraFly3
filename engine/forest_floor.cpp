#include "forest_floor.hpp"
#include "litter.hpp"

#include <cmath>

namespace fly {
void ForestFloor::create(const Gpu &gpu) {
    constexpr auto fmt = VK_FORMAT_R8G8B8A8_UNORM;
    influence.create(gpu, {extent, extent}, fmt,
                     VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    auto surface = duff::material();
    grain.upload(gpu, {duff::side, duff::side}, fmt, surface.data(),
                 surface.size() * sizeof(duff::Texel), duff::levels);
    sites.create(gpu, stride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    project.graphics(gpu, "forest_floor.vert", "forest_floor.frag",
                     {.color = fmt,
                      .depth = VK_FORMAT_UNDEFINED,
                      .cull = VK_CULL_MODE_NONE,
                      .writeDepth = false,
                      .additive = true},
                     {storage(sites, stride)});
}

F4 ForestFloor::update(VkCommandBuffer cmd, uint32_t frame, const ForestPages &pages, Point eye) {
    auto p = eye - pages.origin;
    // At most a two-by-two set of 128 m pages. Include the longest
    // influence of any footprint, even if its trunk is outside the tile.
    constexpr int apron = halfMetres + 16;
    static_assert(2 * apron < pageMetres);
    if (p.x < -64 || p.y < -64 || p.x > pages.width * pageMetres + 64 ||
        p.y > pages.height * pageMetres + 64) {
        return {};
    }
    int left = 8 * int(std::round(p.x / 8.)), bottom = 8 * int(std::round(p.y / 8.));
    const int i0 = std::max(0, (left - apron) / pageMetres),
              i1 = std::min(pages.width - 1, (left + apron) / pageMetres);
    const int j0 = std::max(0, (bottom - apron) / pageMetres),
              j1 = std::min(pages.height - 1, (bottom + apron) / pageMetres);
    // Only the four touching pages can change this cache, including on a
    // vertical descent and asynchronous page arrivals. A reloaded page
    // always supplies the same sites even if its runs have moved in memory.
    unsigned mask = 0;
    for (int j = j0; j <= j1; ++j) {
        for (int i = i0; i <= i1; ++i) {
            auto bounds = pages.bounds[j * pages.width + i];
            if (bounds.minZ <= bounds.maxZ && bounds.minZ < eye.z + 56. &&
                bounds.maxZ > eye.z - 56.) {
                mask |= 1u << ((j - j0) * 2 + i - i0);
            }
        }
    }
    if (!mask) {
        return {};
    }
    if (resident != mask || x != left || y != bottom) {
        size = 0;
        x = left;
        y = bottom;
        resident = mask;

        struct Site {
            float u, v;
            PackedCrown crown;
        };

        static_assert(sizeof(Site) == sizeof(F4));
        auto out = reinterpret_cast<Site *>(static_cast<char *>(sites.ptr) + stride * frame);
        for (int j = j0; j <= j1; ++j) {
            for (int i = i0; i <= i1; ++i) {
                if (!(mask & (1u << ((j - j0) * 2 + i - i0)))) {
                    continue;
                }
                pages.visit(i, j, [&](crown_stream::Run run) {
                    for (unsigned k = run.first; k < run.first + run.count; ++k) {
                        auto tree = pages.trees[k];
                        float u = float(i * pageMetres - x) + float(tree.xy() & 65535u) * (1.f / 512);
                        float v = float(j * pageMetres - y) + float(tree.xy() >> 16) * (1.f / 512);
                        float radius = float(tree.size >> 24) * (1.f / 32);
                        if (std::max(std::abs(u), std::abs(v)) >=
                            halfMetres + 1.79f * radius + .6f) {
                            continue;
                        }
                        // Preserve the stem word exactly to drive species and
                        // diameter with the same calculation as the mesh pass.
                        out[size++] = {u, v, tree};
                    }
                });
            }
        }
        if (size) {
            beginDrawing(cmd, &influence, nullptr, false, {}, true);
            project.bind(cmd, frame);
            vkCmdDraw(cmd, 6, size, 0, 0);
            vkCmdEndRendering(cmd);
            influence.transition(cmd, sampled);
        }
    }
    return size ? F4{float(x - p.x), float(y - p.y), 1.f / (2 * halfMetres), 1.f} : F4{};
}
} // namespace fly
