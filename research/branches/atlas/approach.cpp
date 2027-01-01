#include "renderer.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string_view>
#include <vector>
using namespace fly;

int main(int argc, char **argv) try {
    if (argc < 3 || argc > 5) {
        throw std::runtime_error("crown-flight FILE.rgba bank|dense|gully|quarry|rim|slope|zoom|"
                                 "coast|fjord|inlet|hoven|valley "
                                 "[FRAMES [raw|grid2|grid4|glasses]]");
    }
    std::string_view mode = argv[2];
    int total = argc < 4 ? 48 : std::atoi(argv[3]);
    std::string_view capture = argc > 4 ? argv[4] : "";
    int grid = capture == "grid4" ? 4 : capture == "grid2" ? 2 : 1;
    if (total < 1 || total > 10000 ||
        (grid == 1 && !capture.empty() && capture != "raw" && capture != "glasses")) {
        throw std::runtime_error("Bad frame count or sampling mode");
    }
    Scene scene;
    scene.sensor.glasses = capture == "glasses";
    scene.temporal = capture.empty() || scene.sensor.glasses;
    scene.light.sun = orientation(rad(193.1), rad(51.4)).forward;
    const char *map = "assets/olden.efh";
    VkExtent2D size{};
    V3 velocity{};
    if (mode == "quarry") {
        size = {940, 553};
        scene.light.exposure = 8.6;
        scene.camera = {{6834.83131, 5677.19712, 642.43768},
                        orientation(rad(-9.84566), rad(-15.65442), rad(-2.56694)),
                        rad(5.74508)};
    } else if (mode == "rim") {
        size = {816, 488};
        scene.light.exposure = 8.6;
        scene.camera = {{6810., 5660., 628.}, orientation(rad(-9.), rad(-15.53)), rad(3.9)};
    } else if (mode == "slope") {
        size = {832, 480};
        scene.camera = {{4710., 5010., 572.}, orientation(rad(-8.), rad(-13.)), rad(22.)};
    } else if (mode == "gully") {
        size = {345, 564};
        scene.camera = {{4956.3, 3521.44, 645.495},
                        orientation(rad(-10.3936), rad(-5.19889), rad(3.7876)),
                        rad(13.5547)};
    } else if (mode == "bank" || mode == "dense" || mode == "zoom") {
        size = mode == "dense" ? VkExtent2D{1920, 1080} : VkExtent2D{1120, 700};
        scene.camera = {{4750., 4920., 535.},
                        orientation(rad(mode == "zoom" ? 4. : -12.55), rad(-17.78)),
                        rad(40.)};
    } else if (mode == "hoven" || mode == "valley") {
        // Two crops of the May 2025 panorama from Hoven. See windows.md
        // for the registration and limitations of the comparison.
        bool near = mode == "hoven";
        size = near ? VkExtent2D{794, 723} : VkExtent2D{977, 729};
        scene.light.exposure = 9.35;
        scene.light.sun = orientation(rad(254.52186), rad(33.67108)).forward;
        scene.camera = {{6770.93978, 18286.87313, 997.},
                        near ? orientation(rad(175.65533), rad(-7.23272), rad(1.45620))
                             : orientation(rad(179.71487), rad(-5.01960), rad(.94926)),
                        rad(near ? 2.70872716 : 2.78432156)};
        velocity = {-18., -36., 1.};
    } else if (mode == "coast") {
        map = "assets/fjord.efh";
        size = {2194, 758};
        scene.light.exposure = 9.35;
        scene.camera = {{290.91720133, -18738.34363692, 25.61335617},
                        orientation(rad(83.70240541), rad(1.54055008), rad(-.77655756)),
                        rad(35.30100320)};
        velocity = {18., 36., 1.};
    } else if (mode == "fjord") {
        map = "assets/fjord.efh";
        size = {1920, 1080};
        scene.light.exposure = 9.35;
        scene.camera = {{1630., -18030., 176.}, orientation(rad(50.), rad(-11.)), rad(40.)};
        velocity = {34., 27., 2.};
    } else if (mode == "inlet") {
        size = {1920, 1080};
        scene.light.exposure = 9.35;
        scene.camera = {{18200., -11500., 54.}, orientation(rad(-83.), rad(-4.)), rad(40.)};
        velocity = {-15., 32., 2.};
    } else {
        throw std::runtime_error("Unknown view");
    }
    auto base = scene.camera;
    Terrain field;
    field.load({&map, 1}, 1);
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    using Clock = std::chrono::steady_clock;
    auto start = Clock::now();
    renderer.create(gpu, field, size);
    auto ready = Clock::now();
    printf("# renderer create %.2f ms\n",
           std::chrono::duration<double, std::milli>(ready - start).count());
    Frames queue;
    queue.create(gpu);
    Buffer copy[framesInFlight];
    bool projected[framesInFlight]{};
    size_t bytes = size.width * size.height * 4ull;
    for (auto &b : copy) {
        b.create(gpu, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    }
    auto *file = std::fopen(argv[1], "wb");
    if (!file) {
        throw std::runtime_error("Cannot record");
    }
    constexpr int pre = 6;
    int samples = grid * grid;
    std::vector<uint16_t> sum(samples > 1 ? bytes : 0);
    std::vector<uint8_t> average(sum.size());
    for (int i = -pre; i < total * samples + int(framesInFlight); ++i) {
        unsigned index = (i + pre) % framesInFlight;
        auto &slot = queue.slots[index];
        slot.wait();
        if (i >= int(framesInFlight)) {
            double forest{}, canopy{};
            // The atlas writes the last forest timestamp when present.
            // Near the end of the zoom there can be only branches.
            for (unsigned k = 0; k < slot.report.count; ++k) {
                if (std::string_view(slot.report.names[k]) == "forest") {
                    canopy = slot.report.ms[k];
                    forest += canopy;
                }
            }
            printf("time %u %.3f %.3f %.3f\n", i - unsigned(framesInFlight),
                   projected[index] ? canopy : 0., forest, slot.report.total);
            auto *source = static_cast<const uint8_t *>(copy[index].ptr);
            if (samples > 1) {
                for (size_t j = 0; j < bytes; ++j) {
                    sum[j] += source[j];
                }
                if ((i - int(framesInFlight) + 1) % samples == 0) {
                    for (size_t j = 0; j < bytes; ++j) {
                        average[j] = (sum[j] + samples / 2) / samples;
                        sum[j] = 0;
                    }
                    source = average.data();
                } else {
                    source = nullptr;
                }
            }
            if (source && std::fwrite(source, 1, bytes, file) != bytes) {
                throw std::runtime_error("Cannot write");
            }
        }
        if (i >= total * samples) {
            continue;
        }
        int frame = std::max(i, 0) / samples;
        scene.time = frame / 24.;
        if (mode == "zoom") {
            double u = .5 - .5 * std::cos(pi * frame / std::max(1, total - 1));
            double scale = std::pow(6., u);
            scene.camera.verticalFov = 2. * std::atan(std::tan(.5 * base.verticalFov) / scale);
        } else if (norm2(velocity) > 0.) {
            scene.camera.eye = base.eye + velocity * scene.time;
        } else {
            scene.camera.eye = base.eye + base.axes.forward * (36. * scene.time) +
                               base.axes.right * (10. * scene.time);
        }
        // Subpixel integration at fixed focal length, instance list and
        // texture footprint. Disable reconstruction for each observation.
        if (samples > 1) {
            int sample = std::max(i, 0) % samples;
            scene.camera.offsetX = ((2. * (sample % grid) + 1.) / grid - 1.) / size.width;
            scene.camera.offsetY = ((2. * (sample / grid) + 1.) / grid - 1.) / size.height;
        }
        auto cmd = slot.begin();
        renderer.record(cmd, slot.index, field, scene, &slot);
        projected[index] = renderer.forest.stats.groups != 0;
        if (i == 0) {
            const auto &s = renderer.forest.stats;
            printf("# initial candidates %u groups %u meshes %u\n", s.candidates, s.groups,
                   s.meshes);
        }
        renderer.final.readback(cmd, copy[index]);
        slot.submit();
    }
    queue.drain();
    if (std::fclose(file)) {
        throw std::runtime_error("Incomplete capture");
    }
    return 0;
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
