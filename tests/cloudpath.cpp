#include "clouds.hpp"
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <vector>

using namespace fly;

int main() try {
    // Every residue class modulo the vertical rise gets one ray, even
    // when the horizontal ray wraps before reaching the top. Check all
    // possible quantized rises independently of the GPU.
    for (int h = 1; h <= 512; h++) {
        std::array<uint8_t, 512 * 32> touched{};
        for (int j = 0; j < h; j++) {
            auto first = [&](int z) { return int(std::ceil((512. * (z - j) - 256.) / h)); };
            for (int i = first(0); i < first(32); i++) {
                int z = j + ((i * h + 256) >> 9);
                if (z < 0 || z >= 32 || touched[z * 512 + (i & 511)]++) {
                    return 3;
                }
            }
        }
        if (std::count(touched.begin(), touched.end(), 1) != 512 * 32) {
            return 4;
        }
    }
    Gpu gpu;
    gpu.open();
    Clouds c;
    c.create(gpu);
    constexpr int n = 256 * 256;
    Buffer samples;
    samples.create(gpu, n * 2 * sizeof(F4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto values = static_cast<F4 *>(samples.ptr);
    Pass probe;
    probe.compute(gpu, "cloudpathcheck.comp",
                  {texture(c.body, gpu.repeat), texture(c.source, gpu.linear), storage(samples)},
                  sizeof(F4));
    Frame f;
    f.create(gpu, 0);
    for (double deg : {90., 49., 25., 13., 7., 3.}) {
        V3 sun = orientation(rad(245.), rad(deg)).forward;
        auto params = pack(sun);
        auto cmd = f.begin();
        c.update(cmd, sun, .4);
        f.mark("rebuild");
        constexpr Use edit{storeOnly.layout, storeOnly.stage,
                           storeOnly.access | VK_ACCESS_2_SHADER_STORAGE_READ_BIT};
        for (int i = 0; i < 5; i++) {
            c.body.transition(cmd, edit);
            c.paths.bind(cmd, 0, &params);
            vkCmdDispatch(cmd, c.width / 8, c.width / 8, 1);
            f.mark("bake");
        }
        c.body.transition(cmd, sampled);
        probe.bind(cmd, 0, &params);
        vkCmdDispatch(cmd, 32, 32, 1);
        VkMemoryBarrier2 bar{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        bar.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        bar.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        bar.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        bar.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &bar;
        vkCmdPipelineBarrier2(cmd, &dep);
        f.submit();
        f.wait();
        auto cost = f.report.ms;
        std::sort(cost + 1, cost + 6);
        for (int k = 0; k < 2; k++) {
            double count = 0., direct = 0., source = 0., sky = 0., ref = 0., up = 0., down = 0.;
            for (int i = k; i < n; i += 2) {
                auto a = values[i * 2], b = values[i * 2 + 1];
                if (a.x <= 0.) {
                    continue;
                }
                double x = a.z * 41.;
                double tau = x < 1. ? x / 16. : std::exp2((x - 17.) / 4.);
                direct += a.x * std::abs(std::exp(-tau) - std::exp(-a.y));
                up += a.x * std::abs(a.z - a.w);
                down += a.x * b.x;
                source += a.x * b.y;
                sky += a.x * b.z;
                ref += a.x * b.w;
                count += a.x;
            }
            if (!(count > 0. && direct / count < .04 && source / ref < .08 && sky / count < .03)) {
                return 5;
            }
            printf("sun %2.f°  %s  %.3f ms · T %.4f, uv %.4f %.4f · source %.5f/%.5f (%.1f%%), sky "
                   "%.5f\n",
                   deg, k ? "inside" : "voxel ", cost[3], direct / count, up / count, down / count,
                   source / count, ref / count, source / ref * 100., sky / count);
        }
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
