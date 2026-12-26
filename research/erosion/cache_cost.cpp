#include "erosion_cache.hpp"
#include "frames.hpp"
#include "lakes.hpp"
#include <chrono>
#include <cstdio>
#include <stdexcept>

namespace {
using namespace fly;
using Cache = erosion::Cache;
using Clock = std::chrono::steady_clock;

void measureCache(const Gpu &gpu, const Terrain &field) {
    Lakes lakes;
    lakes.find(field);
    Image heights, wet, climate;
    heights.upload(gpu, {uint32_t(field.width), uint32_t(field.height)}, VK_FORMAT_R16_UNORM,
                   field.values.data(), field.values.size() * sizeof(uint16_t));
    wet.upload(gpu, heights.extent, VK_FORMAT_R8_UNORM, lakes.water.data(), lakes.water.size());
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
    Cache cache;
    Buffer grades;
    auto data = field.grades.payload();
    grades.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, data.data(), data.size_bytes());
    cache.create(gpu, heights, wet, climate, grades);
    VkMemoryRequirements requirements{};
    vkGetImageMemoryRequirements(gpu.device, cache.atlas.handle, &requirements);
    printf("Image requirement %llu bytes alignment %llu\n", (unsigned long long)requirements.size,
           (unsigned long long)requirements.alignment);
    Frame frame;
    frame.create(gpu, 0);
    constexpr int samples = 256, warm = 64;
    constexpr int updates = 8;
    for (int kind = 0; kind < 5; kind++) {
        std::array<double, samples> device, host;
        for (int i = -warm; i < samples; i++) {
            auto cmd = frame.begin();
            double elapsed = 0;
            for (int j = 0; j < updates; ++j) {
                int k = i * updates + j;
                double sign = (k & 1) ? 1. : 0.;
                Point eye{-7040. + (kind ? 10. * sign : 0.), -4800. + (kind >= 2 ? 10. * sign : 0.),
                          930.};
                if (kind >= 3) {
                    eye.x += 1400. * sign;
                }
                auto grid = relativeGrid(field, eye);
                auto start = Clock::now();
                bool run = cache.update(cmd, grid, kind == 4 ? 1440000.f : 0.f);
                elapsed += std::chrono::duration<double, std::micro>(Clock::now() - start).count();
                if (i >= 0 && run != (kind > 0 && kind < 4)) {
                    throw std::runtime_error("Unexpected refresh");
                }
            }
            frame.mark("capture");
            frame.submit();
            frame.wait();
            if (i >= 0) {
                device[i] = frame.report.ms[0] * 1000 / updates;
                host[i] = elapsed / updates;
            }
        }
        auto report = [&](auto &values) {
            std::sort(values.begin(), values.end());
            printf("%.4f %.4f %.4f ", values[samples / 2], values[samples * 95 / 100],
                   values[samples * 99 / 100]);
        };
        printf("%d GPU and CPU us p50/95/99 ", kind);
        report(device);
        report(host);
        puts("");
    }
}
} // namespace

int main() try {
    fly::Terrain field;
    field.loadFjord();
    fly::Gpu gpu;
    gpu.open();
    measureCache(gpu, field);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
