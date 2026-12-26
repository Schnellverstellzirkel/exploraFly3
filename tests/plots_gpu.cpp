#include "pass.hpp"
#include "plots.hpp"
#include "../research/plots/sampling.hpp"
#include <chrono>
#include <cstdio>
#include <stdexcept>

using namespace fly;
using namespace farm::reference;

int main(int argc, char **argv) try {
    using Clock = std::chrono::steady_clock;
    const char *path = argc > 1 ? argv[1] : "assets/olden.plots.v2.zst";
    auto atlas = read(path);
    auto run = [&](const Gpu &gpu, bool olden) {
        Terrain field;
        field.width = field.height = gridSide;
        field.regions.set(0, 0, olden ? Region::olden : Region::fjord);
        Image map;
        auto start = Clock::now();
        loadPlots(gpu, map, field, olden ? path : "no-atlas-needed");
        double ready = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        VkMemoryRequirements memory{};
        vkGetImageMemoryRequirements(gpu.device, map.handle, &memory);
        constexpr int filtered = 65536, count = filtered + 32768;
        struct Probe {
            F4 where;
            std::array<float, 4> measured;
        };
        static_assert(sizeof(Probe) == 32);
        Buffer samples;
        samples.create(gpu, sizeof(Probe) * count, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
        auto points = static_cast<Probe *>(samples.ptr);
        uint32_t seed = 435;
        auto random = [&]() {
            seed = seed * 1664525u + 1013904223u;
            return (seed >> 8) * (1.f / 16777216.f);
        };
        for (int i = 0; i < count; i++) {
            float x = random() * 4200 - 50, y = random() * 4200 - 50;
            if (i % 3 == 0) {
                x = 2500 + random() * 700;
                y = 2400 + random() * 1000;
            }
            if (i % 3 == 1) {
                auto bounds = charts[(i / 3) % 2];
                x = float(pitch * (bounds.x + (i % 7 ? 0 : bounds.w)));
                y = pitch * (bounds.y + random() * bounds.h);
            }
            if (i % 5 == 1) {
                auto bounds = charts[(i / 5) % 2];
                y = float(pitch * (bounds.y + (i % 7 ? 0 : bounds.h)));
                x = pitch * (bounds.x + random() * bounds.w);
            }
            float footprint = .125f * std::exp2(random() * 9.f);
            if (i >= filtered) {
                // Exact texel centres at every level isolate addressing
                // and chart boundaries from finite-precision trilinear filtering.
                footprint = float(pitch << (i % levels));
                x = (std::floor(x / footprint) + .5f) * footprint;
                y = (std::floor(y / footprint) + .5f) * footprint;
            }
            float cosine = i < filtered ? .18f + .82f * random() : 2.f;
            // Repeat identical requests against the 1 × 1 fallback. This
            // exercises its actual texel even when the region test passes.
            points[i].where = {23280 + x, 21480 + y, footprint, i % 10 != 0 ? cosine : 0.f};
        }
        Pass check;
        check.compute(gpu, "plotscheck.comp",
                      {storage(samples), slot(27, texture(map, gpu.linear))});
        auto cmd = gpu.begin();
        check.bind(cmd, 0);
        vkCmdDispatch(cmd, count / 64, 1, 1);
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
        double square = 0, peak = 0, centre = 0;
        Quad error{};
        int active = 0;
        for (int i = 0; i < count; i++) {
            auto q = points[i].where;
            double scale = q.w > 0 && q.w <= 1 ? projectedScale(q.w) : 1.;
            Quad ref =
                olden && q.w > 0 ? sample(*atlas, q.x - 23280., q.y - 21480., q.z, scale) : Quad{};
            active += ref[3] > .001;
            for (int c = 0; c < 4; c++) {
                double err = std::abs(ref[c] - points[i].measured[c]);
                if (!std::isfinite(err)) {
                    throw std::runtime_error("Invalid texture result");
                }
                if (i < filtered) {
                    square += err * err;
                } else {
                    centre = std::max(err, centre);
                }
                peak = std::max(peak, err);
                error[c] = std::max(err, error[c]);
            }
        }
        printf("Atlas %ux%u %lu bytes read+upload %.3f ms, GPU/CPU %d active in %d tests, RMS %.7f "
               "max %.7f\n",
               map.extent.width, map.extent.height, (unsigned long)memory.size, ready, active,
               count, std::sqrt(square / (filtered * 4)), peak);
        printf("Maximum RGBA %.7f %.7f %.7f %.7f. Max texel centre error %.9f\n", error[0],
               error[1], error[2], error[3], centre);
        // Target one packed code for light and two for coverage near steep
        // edges. Keep the much stricter exact-coordinate check for all mips.
        if (std::max({error[0], error[1], error[2]}) > reflectanceRange / 255. ||
            error[3] > 2. / 255. || centre > 1.e-6 || (olden ? active < 10000 : peak != 0)) {
            throw std::runtime_error("Farm probe failed");
        }
    };
    Gpu gpu;
    gpu.open();
    run(gpu, true);
    run(gpu, false);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
