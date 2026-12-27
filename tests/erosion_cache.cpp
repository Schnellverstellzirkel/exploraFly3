#include "erosion_cache.hpp"
#include "erosion.hpp"
#include "lakes.hpp"
#include <cstdio>
#include <stdexcept>

namespace {
using namespace fly;
using Cache = erosion::Cache;

struct Results {
    uint32_t difference, close, broad, level0;
};

struct Params {
    GridFrame grid;
    F4 centre;
};

void run(const Gpu &gpu, const Terrain &field) {
    constexpr uint32_t side = Cache::side, count = side * side;
    Lakes lakes;
    lakes.find(field);
    Image heights, wet;
    heights.upload(gpu, {uint32_t(field.width), uint32_t(field.height)}, VK_FORMAT_R16_UNORM,
                   field.values.data(), field.values.size() * sizeof(uint16_t));
    wet.upload(gpu, heights.extent, VK_FORMAT_R8_UNORM, lakes.water.data(), lakes.water.size());
    Image climate;
    climate.create(gpu, heights.extent, VK_FORMAT_R8G8B8A8_UNORM,
                   VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    {
        Pass relief;
        relief.compute(gpu, "relief.comp", {texture(heights, gpu.linear), output(climate)});
        auto cmd = gpu.begin();
        climate.transition(cmd, storeOnly);
        relief.bind(cmd, 0);
        vkCmdDispatch(cmd, heights.extent.width / 8, heights.extent.height / 8, 1);
        climate.transition(cmd, sampled);
        gpu.finish(cmd);
    }
    Buffer grades;
    auto data = field.grades.payload();
    grades.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, data.data(), data.size_bytes());
    Cache slide, complete;
    slide.create(gpu, heights, wet, climate, grades);
    complete.create(gpu, heights, wet, climate, grades);
    Buffer outputBuffer;
    outputBuffer.create(gpu, count * sizeof(Results), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass compare;
    compare.compute(gpu, "erosion_cachecheck.comp",
                    {texture(slide.atlas, gpu.repeat), texture(complete.atlas, gpu.repeat),
                     storage(outputBuffer), texture(slide.ground, gpu.repeat),
                     texture(complete.ground, gpu.repeat), texture(heights, gpu.linear),
                     texture(wet, gpu.linear), storage(grades)},
                    sizeof(Params));
    Point eye{-7040., -4800., 930.};
    GridFrame base = relativeGrid(field, eye);
    std::vector<Results> stable;
    uint64_t different = 0, moved = 0, entries = 0, anchors = 0, updates = 0, changes = 0;
    for (int i = 0; i < 72; ++i) {
        double x = i < 9 ? (i % 3 - 1) * 10. : i < 36 ? (i - 12) * 10. : 1200. * std::sin(.97 * i);
        double y = i < 9    ? (i / 3 - 1) * 10.
                   : i < 36 ? 250. * std::sin(.43 * i)
                            : 1800. * std::cos(.51 * i);
        auto grid = relativeGrid(field, eye + V3{x, y, 0.});
        Params params{grid, base.anchor};
        auto cmd = gpu.begin();
        if (slide.update(cmd, grid)) {
            updates++;
        }
        if (slide.update(cmd, grid)) {
            throw std::runtime_error("Unnecessary cache update");
        }
        complete.previous = {};
        complete.update(cmd, grid);
        compare.bind(cmd, 0, &params);
        vkCmdDispatch(cmd, side / 8, side / 8, 1);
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
        auto out = static_cast<const Results *>(outputBuffer.ptr);
        if (!i) {
            stable.assign(out, out + count);
        }
        for (uint32_t n = 0; n < count; n++) {
            different += out[n].difference != 0;
            entries++;
            changes += out[n].level0 != stable[n].level0;
            if (i < 9) {
                moved += out[n].close != stable[n].close || out[n].broad != stable[n].broad;
                anchors++;
            }
        }
        auto skip = gpu.begin();
        if (slide.update(skip, relativeGrid(field, eye + V3{6000., 0., 1201.}), 1440000.f)) {
            throw std::runtime_error("Far cache update");
        }
        gpu.finish(skip);
    }
    printf("Erosion cache · %llu updates · %llu texel pairs compared, %llu stale, %llu changed "
           "from initial · %llu stable locations, %llu moved\n",
           (unsigned long long)updates, (unsigned long long)entries, (unsigned long long)different,
           (unsigned long long)changes, (unsigned long long)anchors, (unsigned long long)moved);
    if (different || moved || updates < 50 || changes < 1000000) {
        throw std::runtime_error("Cache consistency");
    }
}
} // namespace

int main() try {
    fly::Terrain field;
    field.loadFjord();
    fly::Gpu gpu;
    gpu.open();
    run(gpu, field);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
