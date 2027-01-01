#include "renderer.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string_view>
using namespace fly;

int main(int argc, char **argv) try {
    if (argc < 3 || argc > 4) {
        throw std::runtime_error("crown-flight FILE.rgba bank|dense|gully|quarry|zoom [FRAMES]");
    }
    std::string_view mode = argv[2];
    int total = argc < 4 ? 48 : std::atoi(argv[3]);
    if (total < 2) {
        throw std::runtime_error("Need at least two frames");
    }
    Scene scene;
    scene.light.sun = orientation(rad(193.1), rad(51.4)).forward;
    VkExtent2D size{};
    if (mode == "quarry") {
        size = {940, 553};
        scene.light.exposure = 8.6;
        scene.camera = {{6834.83131, 5677.19712, 642.43768},
                        orientation(rad(-9.84566), rad(-15.65442), rad(-2.56694)),
                        rad(5.74508)};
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
    } else {
        throw std::runtime_error("Unknown view");
    }
    auto base = scene.camera;
    const char *map = "assets/olden.efh";
    Terrain field;
    field.load({&map, 1}, 1);
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Frames queue;
    queue.create(gpu);
    Buffer copy[framesInFlight];
    size_t bytes = size.width * size.height * 4ull;
    for (auto &b : copy) {
        b.create(gpu, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    }
    auto *file = std::fopen(argv[1], "wb");
    if (!file) {
        throw std::runtime_error("Cannot record");
    }
    constexpr int pre = 6;
    for (int i = -pre; i < total + int(framesInFlight); ++i) {
        unsigned index = (i + pre) % framesInFlight;
        auto &slot = queue.slots[index];
        slot.wait();
        if (i >= int(framesInFlight)) {
            double forest{}, canopy{};
            // The final forest timestamp is the atlas pass on these views.
            for (unsigned k = 0; k < slot.report.count; ++k) {
                if (std::string_view(slot.report.names[k]) == "forest") {
                    canopy = slot.report.ms[k];
                    forest += canopy;
                }
            }
            printf("time %u %.3f %.3f %.3f\n", i - unsigned(framesInFlight), canopy, forest,
                   slot.report.total);
            if (std::fwrite(copy[index].ptr, 1, bytes, file) != bytes) {
                throw std::runtime_error("Cannot write");
            }
        }
        if (i >= total) {
            continue;
        }
        int frame = std::max(i, 0);
        scene.time = frame / 24.;
        if (mode == "zoom") {
            double u = .5 - .5 * std::cos(pi * frame / (total - 1));
            double scale = std::pow(6., u);
            scene.camera.verticalFov = 2. * std::atan(std::tan(.5 * base.verticalFov) / scale);
        } else {
            scene.camera.eye = base.eye + base.axes.forward * (36. * scene.time) +
                               base.axes.right * (10. * scene.time);
        }
        auto cmd = slot.begin();
        renderer.record(cmd, slot.index, field, scene, &slot);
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
