#include "approach.hpp"
#include "buffer_dependency.hpp"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <numeric>

int main() {
    using namespace fly;
    Gpu gpu;
    gpu.open();
    CameraPipeline camera;
    camera.allocateSensor(gpu, {480, 270});
    camera.createOptics(gpu);
    Approach approach;
    auto now = std::chrono::steady_clock::now;
    auto start = now();
    approach.create(gpu, camera);
    auto ms = std::chrono::duration<double, std::milli>(now() - start).count();
    auto &sun = approach.sun;
    Buffer counters;
    counters.create(gpu, 6 * sizeof(uint32_t), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto result = static_cast<uint32_t *>(counters.ptr);
    std::memset(result, 0, counters.size);
    Pass scan;
    scan.compute(
        gpu, "solarcheck.comp",
        {texture(sun.directory, gpu.nearest), texture(sun.tiles, gpu.nearest), storage(counters)},
        sizeof(F4));
    auto cmd = gpu.begin();
    scan.bind(cmd, 0, &sun.layout.tile);
    auto grid = sun.directory.extent;
    vkCmdDispatch(cmd, (grid.width + 7) / 8, (grid.height + 7) / 8, 1);
    bufferDependency(cmd, counters, 0, counters.size, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                     VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT,
                     VK_ACCESS_2_HOST_READ_BIT);
    gpu.finish(cmd);
    uint32_t total = std::accumulate(result, result + 6, 0u);
    std::printf("Scene load %.1f ms, %u pages, %u duplicated texels, vertical transport distance\n",
                ms, sun.used, total);
    const char *labels[] = {"exact",       "(0,1] cm",    "(1,2.5] cm",
                            "(2.5,10] cm", "(10,100] cm", "over 1 m"};
    for (int i = 0; i < 6; i++) {
        std::printf("  %s %u (%.4f%%)\n", labels[i], result[i],
                    100. * result[i] / std::max(1u, total));
    }
    return total && result[0] == total ? 0 : 1;
}
