#include "lanes.hpp"
#include "pass.hpp"
#include "survey.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace {
using namespace fly;

struct Test {
    float range, density, reach;
    int count, overhead;
};

struct Batch {
    std::vector<F4> tree;
    std::vector<uint32_t> tags;

    Batch(const Terrain &field, Region region) {
        auto roads = lanes::read("assets/lanes.efl");
        Survey survey;
        survey.read(field);
        if (region == Region::olden) {
            survey.observed = readCrowns();
        }
        std::array<PackedCrown, crownCapacity> packed;
        for (unsigned page = 0; page < Survey::pages; ++page) {
            int px = int(page % 320) * 128 - 20480, py = int(page / 320) * 128 - 20480;
            bool inside = region == Region::fjord
                              ? px >= 3900 && px <= 4580 && py >= -15500 && py <= -14300
                              : px >= 4120 && px <= 4896 && py >= 2840 && py <= 3610;
            if (!inside) {
                continue;
            }
            auto span = fillCrownPage(packed, field, survey, region, page, roads, survey.observed);
            for (unsigned i = 0; i < span.count; ++i) {
                auto p = packed[i];
                double x = px + (p.xy() & 65535u) / 512., y = py + (p.xy() >> 16) / 512.;
                auto previous = std::round(field.elevation(x, y) * 16.) / 16.;
                tags.push_back(p.site);
                tree.push_back({float(x - field.origin.x), float(y - field.origin.y),
                                float(altitude(uint16_t(p.size))), float(previous)});
            }
        }
        if (tree.empty()) {
            throw std::runtime_error("Empty forest sample");
        }
    }
};

void sweep(const Gpu &gpu, Region region) {
    const char *path = region == Region::fjord ? "assets/fjord.efh" : "assets/olden.efh";
    Terrain field;
    field.load({&path, 1}, 1);
    Batch batch(field, region);
    size_t n = batch.tree.size();
    Image heights, lakes;
    heights.upload(gpu, {uint32_t(field.width), uint32_t(field.height)}, VK_FORMAT_R16_UNORM,
                   field.values.data(), field.values.size() * sizeof(uint16_t));
    // These are dry slope plots. No local lake index or moving bearing cache.
    std::vector<uint8_t> zero(gridArea);
    lakes.upload(gpu, {gridSide, gridSide}, VK_FORMAT_R8_UNORM, zero.data(), zero.size());
    Buffer samples, answer, grades, sites;
    auto words = field.grades.payload();
    constexpr auto storageUse = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    sites.upload(gpu, storageUse, batch.tags.data(), n * sizeof(uint32_t));
    samples.upload(gpu, storageUse, batch.tree.data(), n * sizeof(F4));
    answer.create(gpu, n * sizeof(F4), storageUse, true);
    grades.upload(gpu, storageUse, words.data(), words.size_bytes());
    Pass pass;
    pass.compute(gpu, "stem_contact.comp",
                 {storage(samples), storage(answer), storage(grades), texture(lakes, gpu.linear),
                  storage(sites), slot(19, texture(heights, gpu.linear)),
                  slot(20, texture(heights, gpu.repeat))},
                 sizeof(Test));
    std::vector<float> prior(n), residual(n), lastZ(n), detailed;
    auto graded = std::count_if(batch.tags.begin(), batch.tags.end(),
                                [](uint32_t t) { return t & PackedCrown::middle; });
    if (!graded) {
        throw std::runtime_error("Missing terrain survey");
    }
    detailed.reserve(graded);
    std::printf("%s  %zu roots, %zu on measured facets    absolute errors in metres\n", path, n,
                size_t(graded));
    std::puts("view   radius    old_p95  new_p95  survey95  new_max  over_1m  cut_jump");
    float density = float(.125 * 700 / std::tan(rad(20.5)));
    for (int view : {0, 1}) {
        float last = -1;
        for (float r : {.125f, .1875f, .21875f, .24999f, .25001f, .375f, .4375f, .49999f,
                        .50001f, .74999f, .75001f, .8125f, .875f, .9375f, .99999f, 1.00001f,
                        1.49999f, 1.50001f, 1.625f, 1.75f, 1.875f, 1.99999f, 2.00001f}) {
            Test test{r, density, float(CrownRange::morphReach), int(n), view};
            auto cmd = gpu.begin();
            pass.bind(cmd, 0, &test);
            vkCmdDispatch(cmd, (n + 63) / 64, 1, 1);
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

            float jump = 0;
            unsigned metre = 0;
            bool cut = r - last < .00003f;
            detailed.clear();
            for (size_t i = 0; i < n; ++i) {
                F4 error = static_cast<const F4 *>(answer.ptr)[i];
                if (!std::isfinite(error.x) || !std::isfinite(error.y) || !std::isfinite(error.z)) {
                    throw std::runtime_error("Non-finite contact");
                }
                prior[i] = std::abs(error.y);
                residual[i] = std::abs(error.x);
                if (batch.tags[i] & PackedCrown::middle) {
                    detailed.push_back(residual[i]);
                }
                metre += residual[i] > 1;
                if (cut) {
                    jump = std::max(jump, std::abs(lastZ[i] - error.z));
                }
                lastZ[i] = error.z;
            }
            std::sort(prior.begin(), prior.end());
            std::sort(residual.begin(), residual.end());
            std::sort(detailed.begin(), detailed.end());
            size_t p = n * 95 / 100;
            float measured = detailed[detailed.size() * 95 / 100];
            std::printf("%-5s %8.5f %8.3f %8.3f %9.3f %8.3f %7u", view ? "above" : "side", r,
                        prior[p], residual[p], measured, residual.back(), metre);
            if (cut) {
                std::printf(" %9.5f", jump);
            }
            std::puts("");
            // At 2.5 m the vertical code contributes up to 1/32 m.
            // On the 5 m plateau allow half a predictor step plus one
            // full code. At settled coarser cuts we read the host directly.
            bool missed = (r <= .1875f && measured > .04f) || (r == .375f && measured > .375f) ||
                          (cut && r > .5f && residual[p] > 1.f / 32);
            if (jump > .002f || missed) {
                throw std::runtime_error("Terrain contact or transition failed");
            }
            last = r;
        }
    }
}
} // namespace

int main() try {
    fly::Gpu gpu;
    gpu.open();
    sweep(gpu, fly::Region::fjord);
    sweep(gpu, fly::Region::olden);
} catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 2;
}
