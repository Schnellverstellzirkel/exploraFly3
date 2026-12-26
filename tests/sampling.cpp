#include "air.hpp"
#include "pass.hpp"
#include <cstdio>
#include <exception>
using namespace fly;

int main() try {
    Gpu gpu;
    gpu.open();
    air::Sun sun;
    sun.build();
    air::Scatter diffuse;
    diffuse.build(sun);
    Image a, b;
    a.upload(gpu, {sun.width, sun.height}, VK_FORMAT_R32G32B32A32_SFLOAT, sun.pixels.data(),
             sizeof sun.pixels);
    b.upload(gpu, {diffuse.width, diffuse.height}, VK_FORMAT_R32G32B32A32_SFLOAT,
             diffuse.pixels.data(), sizeof diffuse.pixels);
    Buffer result;
    result.create(gpu, 128 * 64 * 2 * sizeof(F4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass pass;
    pass.compute(gpu, "probe.comp",
                 {texture(a, gpu.linear), texture(b, gpu.linear), storage(result)});
    auto cmd = gpu.begin();
    pass.bind(cmd, 0);
    vkCmdDispatch(cmd, 16, 8, 1);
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
    auto data = static_cast<F4 *>(result.ptr);
    double maxA = 0, maxB = 0;
    for (int y = 0; y < 64; y++) {
        for (int x = 0; x < 128; x++) {
            double h = air::top * y * y / 4096, mu = (x - 20.5) / 108.;
            auto i = 2 * (y * 128 + x);
            maxA = std::max(maxA, length(sun.atHeight(h, mu) - data[i].xyz()));
            maxB = std::max(maxB, length(diffuse.atHeight(h, mu) - data[i + 1].xyz()));
            if (data[i].w != 1 || data[i + 1].w != 1) {
                return 2;
            }
        }
    }
    printf("GPU–CPU · maximum distances over 8192 pairs %.7g, %.7g\n", maxA, maxB);
    return maxA < .002 && maxB < .0001 ? 0 : 1;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
