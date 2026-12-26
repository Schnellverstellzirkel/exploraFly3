#pragma once
#include <bit>
#include <stdexcept>
#include <array>
#include "renderer.hpp"

// Offline comparison only. Find severe, physically realizable mountain
// penumbrae using the actual packed skyline made by the current renderer.
namespace fly::cabin_test {
struct Site {
    const char *name;
    Point target;
    double score{}, radius{}, clearance{};
};

inline std::array<Site, 4> edges(Renderer &renderer, const Terrain &field, const Gpu &gpu,
                                 Scene scene) {
    auto &shadow = renderer.shadow;
    auto &image = shadow.field;
    constexpr int n = 512;
    Buffer subset;
    subset.create(gpu, n * n * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto cmd = gpu.begin();
    shadow.update(cmd, scene.light.sun);
    image.transition(cmd, copyFrom);
    auto sweep = shadow.sweep.axis;
    V3 centre = (scene.aircraft.centre - field.origin) / gridStep;
    int dims[2] = {int(image.extent.width), int(image.extent.height)};
    bool swap = sweep.x > 0.;
    if (swap) {
        std::swap(centre.x, centre.y);
        std::swap(dims[0], dims[1]);
    }
    double delta = double(sweep.z) * sweep.y;
    centre.y -= (centre.x - sweep.w) * delta;
    int originX = std::clamp(int(centre.x) - n / 2, 0, dims[0] - n);
    int wrap = int(std::floor(centre.y / dims[1])) * dims[1];
    int originY = std::clamp(int(centre.y - wrap) - n / 2, 0, dims[1] - n);
    VkBufferImageCopy area{};
    area.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    area.imageOffset = swap ? VkOffset3D{originY, originX, 0} : VkOffset3D{originX, originY, 0};
    area.imageExtent = {n, n, 1};
    vkCmdCopyImageToBuffer(cmd, image.handle, copyFrom.layout, subset.handle, 1, &area);
    image.transition(cmd, sampled);
    gpu.finish(cmd);
    auto codes = static_cast<uint32_t *>(subset.ptr);
    auto profile = [&](int i, int j) {
        uint32_t bits = codes[swap ? i * n + j : j * n + i];
        double c = bits & 32767u;
        constexpr uint32_t step = (15u * (1u << 23u) + 63u) / 127u;
        double radius =
            std::bit_cast<float>(std::bit_cast<uint32_t>(.125f) + ((bits >> 15u) & 127u) * step);
        return V3{c == 0. ? -4096. : std::min(c * .125 - 128., 4. * c - 2112.), radius, 0};
    };
    std::array<Site, 4> sites = {Site{"wide"}, Site{"short"}, Site{"steep"}, Site{"crease"}};
    for (int j = 1; j < n - 1; ++j) {
        for (int i = 1; i < n - 1; ++i) {
            V3 a = profile(i, j), b = profile(i + 1, j), c = profile(i, j + 1),
               d = profile(i + 1, j + 1);
            auto pick = [&](int k, V3 air, double f, double score) {
                if (score <= sites[k].score || air.x < 8. || air.x > 3300.) {
                    return;
                }
                double x = i + originX + f;
                double y = j + originY + wrap + f + (x - sweep.w) * delta;
                if (swap) {
                    std::swap(x, y);
                }
                Point target = field.origin + V3{x * gridStep, y * gridStep, air.x};
                target.z = air.x;
                double clearance = target.z - field.ground(target);
                if (clearance < 8.) {
                    return;
                }
                sites[k] = {sites[k].name, target, score, air.y, clearance};
            };
            V3 avg = (a + b + c + d) * .25;
            double gradient = std::max(std::abs(a.x - d.x), std::abs(b.x - c.x));
            if (avg.y > 4.) {
                pick(0, avg, .5, 1. / (.1 + std::abs(avg.y - 7.)));
            }
            pick(1, avg, .5, 1. / avg.y);
            pick(2, avg, .5, gradient / avg.y);
            double kink = std::abs(b.x - 2 * a.x + profile(i - 1, j).x) +
                          std::abs(c.x - 2 * a.x + profile(i, j - 1).x);
            pick(3, a, 0, kink / a.y);
        }
    }
    return sites;
}
} // namespace fly::cabin_test
