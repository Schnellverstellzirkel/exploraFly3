#include "terrain.hpp"
#include "pass.hpp"
#include <cstdio>
#include <exception>
using namespace fly;

int main() try {
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    field.origin = field.origin + V3{480000, -405000, 0};
    Image heights;
    heights.upload(gpu, {uint32_t(field.width), uint32_t(field.height)}, VK_FORMAT_R16_UNORM,
                   field.values.data(), field.values.size() * 2);
    constexpr int n = 65536;
    Buffer samples;
    samples.create(gpu, sizeof(F4) * n, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto values = static_cast<F4 *>(samples.ptr);
    unsigned seed = 42;
    auto random = [&]() {
        seed = 1664525u * seed + 1013904223u;
        return float(seed) * (1.f / 4294967296.f);
    };
    for (int i = 0; i < n; ++i) {
        float x = random() * field.width, y = random() * field.height;
        if (i < n / 2) {
            x = std::round(x * 4) / 4;
            y = std::round(y * 4) / 4;
        }
        values[i] = {x, y, 1e6f, 1e6f};
    }
    Pass pass;
    pass.compute(gpu, "groundcheck.comp", {texture(heights, gpu.linear), storage(samples)},
                 sizeof(GridFrame));
    auto frame = relativeGrid(field, {479336.033, -405455.782, 240});
    auto cmd = gpu.begin();
    pass.bind(cmd, 0, &frame);
    vkCmdDispatch(cmd, n / 64, 1, 1);
    VkMemoryBarrier2 bar{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    bar.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    bar.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    bar.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    bar.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &bar;
    vkCmdPipelineBarrier2(cmd, &dep);
    gpu.finish(cmd);
    double maxError = 0, rms = 0, grid = 0, roundTrip = 0;
    for (int i = 0; i < n; i++) {
        F4 p = values[i];
        double ref =
            field.elevation(field.origin.x + p.x * gridStep, field.origin.y + p.y * gridStep);
        double e = std::abs(p.z - ref);
        if (!std::isfinite(e) || !std::isfinite(p.w)) {
            return 2;
        }
        rms += e * e;
        maxError = std::max(maxError, e);
        roundTrip = std::max(roundTrip, std::abs(p.w - ref));
        if (i < n / 2) {
            grid = std::max(grid, e);
        }
    }
    printf("Heights CPU/GPU · quarter-grid max %.6f m, arbitrary RMS %.6f max %.6f m, via eye max "
           "%.6f m\n",
           grid, std::sqrt(rms / n), maxError, roundTrip);
    return grid < .001 && maxError < .001 && roundTrip < .01 ? 0 : 1;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
