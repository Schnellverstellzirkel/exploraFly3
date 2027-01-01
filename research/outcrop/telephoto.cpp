// Separate the optical demand from the selected geometry and the strip budget.
// The observed counters are copied on a separate, untimed draw for each view.
#include "relief.hpp"
#include "buffer_dependency.hpp"
#include "resident_lakes.hpp"
#include "contact.lakes.hpp"
#include "survey.hpp"
#include "frames.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <array>
#include <cmath>
#include <chrono>
#include <vector>
#include <stdexcept>
using namespace fly;

namespace {
struct View {
    const char *name;
    Camera camera;
};

void run(const Gpu &gpu, const char *asset, std::span<const View> views, int height, int n,
         int turns) {
    VkExtent2D extent{uint32_t(16 * height / 9), uint32_t(height)};
    Terrain field;
    field.load({&asset, 1}, 1);
    Image mask;
    std::vector<Lake> lakes;
    ContactLakes guard;
    uploadLakes(gpu, mask, lakes, field, &guard);
    Survey cover;
    cover.read(field);
    Relief relief;
    relief.create(gpu, field, &mask, &cover, &guard);
    auto &stream = relief.outcrop.stream;
    if (!stream.handle) {
        throw std::runtime_error("Run with outcrops enabled");
    }
    Image depth;
    depth.create(gpu, extent, VK_FORMAT_D32_SFLOAT,
                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    constexpr VkDeviceSize header = sizeof(Outcrops::commands) + sizeof(uint32_t);
    constexpr auto all = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    Buffer counters;
    counters.create(gpu, header, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Buffer reference[2];
    size_t pixelCount = extent.width * size_t(extent.height);
    for (auto &b : reference) {
        b.create(gpu, pixelCount * sizeof(float), VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    }
    Frame frame;
    frame.create(gpu, 0);

    constexpr std::array angles{1.5, 2.4, 3.8, 4.7, 5.6, 6.6, 7.6, 9., 15., 32.};
    for (auto view : views) {
        for (int angle = 0; angle < (turns ? turns : int(angles.size())); ++angle) {
            Camera camera = view.camera;
            double degrees = angles[angle % angles.size()];
            if (turns) {
                // Incommensurate phases exercise rolled and decentered lenses.
                auto f = camera.axes.forward;
                double yaw = std::atan2(f.x, f.y) + angle * rad(137.507764);
                double pitch = std::asin(f.z) + rad(14.) * std::cos(angle * 1.393);
                camera.axes = orientation(yaw, pitch, angle * rad(89.5));
                camera.eye.z += 553. * (1. - std::cos(angle * .37));
                camera.offsetX = .31 * std::sin(angle * 3.);
                camera.offsetY = .29 * std::cos(angle * 2.7);
                degrees = angles[angle % 7];
            }
            camera.verticalFov = rad(degrees);
            double request = viewDensity(camera, extent.height, 168.);
            for (int pass = 0; pass < (turns ? 1 : 2); ++pass) {
                double limit = turns || pass ? maxViewDensity : 2048.;
                if (pass && request <= 2048.) {
                    continue;
                }
                struct Timing {
                    MeshLimits selected{};
                    int patches{};
                    uint32_t strips{}, fallback{}, triangles{}, maxGrid{};
                    std::vector<double> samples, recorded;
                } pair[2];
                for (int j = -8; j < 2 * n + 2; ++j) {
                    int k = ((j + 8) ^ (j + 8) / 2) & 1;
                    if (j >= 2 * n) {
                        k = j - 2 * n;
                    }
                    int i = j / 2;
                    auto &s = pair[k];
                    relief.horizon = k;
                    auto &selected = s.selected;
                    auto cmd = frame.begin();
                    if (i == n) {
                        bufferDependency(cmd, stream, 0, header, all,
                                         VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT,
                                         VK_PIPELINE_STAGE_2_CLEAR_BIT,
                                         VK_ACCESS_2_TRANSFER_WRITE_BIT);
                        vkCmdFillBuffer(cmd, stream.handle, 0, header, 0);
                        bufferDependency(cmd, stream, 0, header, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                                         VK_ACCESS_2_TRANSFER_WRITE_BIT, all,
                                         VK_ACCESS_2_MEMORY_READ_BIT |
                                             VK_ACCESS_2_MEMORY_WRITE_BIT);
                    }
                    auto t = std::chrono::steady_clock::now();
                    s.patches = relief.draw(cmd, 0, field, depth, camera, std::min(limit, request),
                                            false, 0., &selected);
                    auto elapsed = std::chrono::duration<double, std::micro>(
                                       std::chrono::steady_clock::now() - t)
                                       .count();
                    frame.mark("terrain");
                    if (i == n) {
                        bufferDependency(cmd, stream, 0, header, all, VK_ACCESS_2_MEMORY_WRITE_BIT,
                                         VK_PIPELINE_STAGE_2_COPY_BIT,
                                         VK_ACCESS_2_TRANSFER_READ_BIT);
                        depth.readback(cmd, reference[k]);
                        VkBufferCopy copy{0, 0, header};
                        vkCmdCopyBuffer(cmd, stream.handle, counters.handle, 1, &copy);
                    }
                    frame.submit();
                    frame.wait();
                    if (j >= 0 && i < n) {
                        s.samples.push_back(frame.report.ms[0]);
                        s.recorded.push_back(elapsed);
                    }
                    if (i == n) {
                        auto *words = static_cast<const uint32_t *>(counters.ptr);
                        for (int bin = 0; bin < Outcrops::bins; ++bin) {
                            s.triangles += words[5 * bin + 1] * (words[5 * bin] / 3);
                        }
                        s.maxGrid = s.patches ? words[5 * 5] / 3 : 1024;
                        if (s.triangles > 4000000u) {
                            throw std::runtime_error("Triangle cap exceeded");
                        }
                        s.strips = words[35];
                        s.fallback = words[31];
                    }
                }
                std::printf("%s %.2f %.0f", view.name, degrees, limit);
                for (auto &s : pair) {
                    std::sort(s.samples.begin(), s.samples.end());
                    std::sort(s.recorded.begin(), s.recorded.end());
                    std::printf(" %.1f %d %u %u %u %.5f %.2f", s.selected.density, s.patches,
                                s.strips, s.triangles, s.fallback, s.samples[n / 2],
                                s.recorded[n / 2]);
                }
                size_t different = 0;
                for (size_t p = 0; p < pixelCount; ++p) {
                    different += static_cast<const uint32_t *>(reference[0].ptr)[p] !=
                                 static_cast<const uint32_t *>(reference[1].ptr)[p];
                }
                std::printf(" %zu %u %u\n", different, pair[0].maxGrid, pair[1].maxGrid);
                if (different && bool(pair[0].fallback) == bool(pair[1].fallback) &&
                    pair[0].maxGrid == pair[1].maxGrid &&
                    pair[0].selected.density == pair[1].selected.density) {
                    throw std::runtime_error("Different terrain depth after horizon clipping");
                }
            }
        }
    }
}
} // namespace
int main(int argc, char **argv) try {
    int height = argc > 1 ? std::atoi(argv[1]) : 1080;
    int n = argc > 2 ? std::atoi(argv[2]) : 15;
    int turns = argc > 3 ? std::atoi(argv[3]) : 0;
    if (turns < 0 || turns > 2048 || height < 90 || height > 2160 || n < 1 || n > 500) {
        throw std::runtime_error("Expected [height 90-2160] [samples 1-500] [sweep 0-2048]");
    }
    Gpu gpu;
    gpu.open();
    std::puts("site fov limit [frustum, horizon] selected patches strips triangles fallback gpu_ms "
              "record_us depth_changes frustum_grid horizon_grid");
    View olden[] = {
        {"hoven",
         {{6770.94, 18286.87, 997.}, orientation(rad(178.93208), rad(-1.344055), rad(.706966))}},
        {"forest",
         {{6770.94, 18286.87, 997.}, orientation(rad(175.65533), rad(-7.23272), rad(1.456205))}},
        {"valley",
         {{6770.94, 18286.87, 997.}, orientation(rad(186.63782), rad(-3.12441), rad(.423133))}}};
    View fjord[] = {
        {"sea",
         {{290.9172, -18738.34364, 25.61336},
          orientation(rad(83.702405), rad(1.54055), rad(-.776558))}},
        {"crag", {{290.9172, -18738.34364, 25.61336}, orientation(rad(47.71912), rad(9.41393))}}};
    run(gpu, "assets/olden.efh", olden, height, n, turns);
    run(gpu, "assets/fjord.efh", fjord, height, n, turns);
    std::fflush(stdout);
    std::fprintf(stderr, "Terrain adapted from © Kartverket under CC BY 4.0\n");
    return 0;
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
