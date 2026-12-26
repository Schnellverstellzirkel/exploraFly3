#include "pass.hpp"
#include "space.hpp"
#include "stencil.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <exception>
using namespace fly;

namespace {
struct Stats {
    double squared{}, step2{}, mean{};
    size_t n{}, steps{};

    void add(double error, double lastError, bool first) {
        squared += error * error;
        mean += error;
        n++;
        if (!first) {
            double e = error - lastError;
            step2 += e * e;
            steps++;
        }
    }

    double rms() const { return std::sqrt(squared / n); }

    double motion() const { return std::sqrt(step2 / steps); }

    double bias() const { return mean / n; }
};
} // namespace

int main() try {
    constexpr int frames = 8, angles = 4, scales = 4, ratios = 4, samples = 64 * 16;
    constexpr int charts = 4, views = frames * angles * scales * ratios;
    Gpu gpu;
    gpu.open();
    wyvern::Lettering font;
    wyvern::Stencil sheet(font);
    Image ink;
    ink.upload(gpu, {sheet.width, sheet.width}, VK_FORMAT_R8G8B8A8_UNORM, sheet.atlas.data(),
               sheet.atlas.size() * sizeof(wyvern::Stencil::Ink), sheet.levels);
    Buffer data;
    data.create(gpu, charts * views * samples * sizeof(F4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                true);
    Pass pass;
    pass.compute(gpu, "stencil-sample.comp", {storage(data), slot(9, texture(ink, gpu.linear))});
    auto cmd = gpu.begin();
    pass.bind(cmd, 0);
    vkCmdDispatch(cmd, 8, 2, charts * views);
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
    auto *pixels = static_cast<F4 *>(data.ptr);
    std::array<std::array<Stats, ratios + 1>, charts> reference{}, filtered{};
    for (int i = 0; i < charts * views * samples; ++i) {
        auto sample = pixels[i], prior = pixels[std::max(0, i - samples)];
        if (sample.w != 1.f ||
            !(sample.z >= 0 && sample.z <= 1 && sample.y >= 0 && sample.y <= 1)) {
            return 1;
        }
        int ratio = (i / (samples * frames * angles * scales)) % ratios;
        int chart = i / (views * samples);
        auto &iso = reference[chart], &test = filtered[chart];
        for (auto k : {ratio, ratios}) {
            bool first = (i / samples) % frames == 0;
            iso[k].add(sample.y - sample.x, prior.y - prior.x, first);
            test[k].add(sample.z - sample.x, prior.z - prior.x, first);
        }
    }
    constexpr const char *labels[]{"release", "seat", "danger", "walkway"};
    for (int chart = 0; chart < charts; chart++) {
        printf("%s\n", labels[chart]);
        auto &iso = reference[chart], &test = filtered[chart];
        for (int k = 0; k <= ratios; k++) {
            constexpr const char *names[]{"1x", "2x", "4x", "8x", "all"};
            printf(
                "%s (%zu samples)  spatial %.6f -> %.6f  motion %.6f -> %.6f  bias %.6f -> %.6f\n",
                names[k], iso[k].n, iso[k].rms(), test[k].rms(), iso[k].motion(), test[k].motion(),
                iso[k].bias(), test[k].bias());
        }
        if (test.back().rms() >= iso.back().rms() || test.back().motion() >= iso.back().motion()) {
            return 2;
        }
    }
    return 0;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 3;
}
