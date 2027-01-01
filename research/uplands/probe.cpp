// Small, repeatable moving views of the land materials using the game renderer.
// Position et al. are survey-local. Pass a negative z for height above ground.
#include "png.hpp"
#include "renderer.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

int main(int argc, char **argv) try {
    using namespace fly;
    bool cross = argc >= 16 && std::string_view(argv[argc - 2]) == "--cross";
    double fov = cross ? std::stod(argv[argc - 1]) : 55.;
    if (cross) {
        argc -= 2;
    }
    if (!(fov >= 1.5 && fov <= 110.) || (argc != 14 && argc != 16)) {
        throw std::invalid_argument(
            "uplands-probe out-dir region x y z heading pitch sunHeading "
            "sunPitch width frames speed save-interval [windEast windNorth] [--cross verticalFov]");
    }
    const auto number = [argv](int i) { return std::stod(argv[i]); };
    const int width = std::stoi(argv[10]);
    const int frames = std::stoi(argv[11]);
    const int every = std::stoi(argv[13]);
    if (width < 64 || width > 4096 || frames < 1 || every < 0) {
        throw std::invalid_argument("Invalid width, count or interval");
    }
    const std::string file = "assets/" + std::string(argv[2]) + ".efh";
    const char *path = file.c_str();
    Terrain field;
    field.load({&path, 1}, 1);

    const VkExtent2D size{unsigned(width), unsigned(width * 9 / 16)};
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Frames slots;
    slots.create(gpu, true);
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    std::filesystem::path dir(argv[1]);
    std::filesystem::create_directories(dir);
    Scene state;
    if (argc == 16) {
        V3 wind{number(14), number(15), 0};
        state.wind.speed = std::hypot(wind.x, wind.y);
        if (state.wind.speed > 0) {
            state.wind.direction = unit(wind);
        }
    }
    state.weather.cover = 0.;
    state.sensor.automatic = true;
    state.light.sun = orientation(rad(number(8)), rad(number(9))).forward;
    state.camera.axes = orientation(rad(number(6)), rad(number(7)), 0.);
    state.camera.verticalFov = rad(fov);
    Point eye{number(3), number(4), number(5)};
    double elevation = field.elevation(eye.x, eye.y);
    if (eye.z < 0.) {
        eye.z = std::max(elevation, 0.) - eye.z;
    }
    printf("Eye %.2f %.2f %.2f, elevation %.2f m\n", eye.x, eye.y, eye.z, elevation);
    auto level = orientation(rad(number(6)), 0., 0.);
    V3 velocity = (cross ? level.right : level.forward) * number(12);
    std::vector<double> land;
    constexpr int warm = 12;
    for (int i = -warm; i < frames; ++i) {
        state.time = 1. + i / 120.;
        state.camera.eye = eye + velocity * (i / 120.);
        bool save = i >= 0 && every && (i % every == 0);
        auto &frame = slots.slots[(i + warm) % framesInFlight];
        auto cmd = frame.begin();
        renderer.record(cmd, frame.index, field, state, &frame);
        if (save) {
            renderer.final.readback(cmd, copy);
        }
        frame.submit();
        frame.wait();
        if (i < 0) {
            continue;
        }
        for (unsigned j = 0; j < frame.report.count; ++j) {
            if (std::string_view(frame.report.names[j]) == "land") {
                land.push_back(frame.report.ms[j]);
            }
        }
        if (save) {
            savePng((dir / (std::to_string(i) + ".png")).c_str(), size, copy);
        }
    }
    if (!land.empty()) {
        std::sort(land.begin(), land.end());
        printf("land %zu frames p50 %.4f p95 %.4f ms\n", land.size(),
               land[(land.size() - 1) / 2], land[95 * (land.size() - 1) / 100]);
    }
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
