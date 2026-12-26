#include "flight.hpp"
#include "png.hpp"
#include "renderer.hpp"
#include "wyvern.hpp"
#include <cstdio>
#include <stdexcept>
#include <string>
using namespace fly;

namespace {
struct Station {
    const char *name;
    V3 target;
    double heading, pitch, range, vfov;
};

constexpr Station cameras[]{{"port", {-.22, 2.76, .04}, 121, -5, 8.5, 26},
                            {"lip", {-.28, 4.27, -.015}, 120, -7, 3.8, 24},
                            {"gear", {.46, 4.36, .06}, -111, -3, 2.43, 22},
                            {"throat", {-.44, 4.01, .26}, 156, -9, .51, 42},
                            {"root", {-.64, 2.1, -.47}, 143, 9.5, 3.0, 20},
                            {"core", {-.64, 2.1, -.47}, 176, 0, 2.1, 21},
                            {"shutter", {-.68, 1.51, -.58}, 45, 26, 2.1, 24},
                            {"door", {-.648, 1.31, -.744}, 7, 14, .72, 32},
                            {"deck", {-.42, 1.28, .97}, 145, -30, 2.3, 21}};
} // namespace

// Native Vulkan views with the rotors stopped for mechanical inspection.
int main(int argc, char **argv) try {
    if (argc != 2) {
        throw std::runtime_error("cooling-shot FILE_PREFIX");
    }
    constexpr VkExtent2D size{1024, 672};
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);

    Point origin{-4400, 9230, 950};
    auto frame = launch(origin, rad(116));
    frame.pose = attitude(rad(116), 0, 0);
    frame.rotorPhase = rad(13);
    Scene scene;
    scene.temporal = false;
    scene.light.sun = orientation(rad(25), rad(37)).forward;
    scene.aircraft = airView(frame);
    scene.aircraft.rpm = 0;
    scene.density = 195;
    for (auto &c : cameras) {
        auto look = frame.pose * attitude(rad(c.heading), rad(c.pitch));
        scene.camera = cockpitCamera(frame, rad(c.vfov));
        scene.camera.axes = look.axes();
        scene.camera.eye = origin + frame.pose * c.target - scene.camera.axes.forward * c.range;
        auto cmd = gpu.begin();
        renderer.record(cmd, 0, field, scene);
        renderer.final.readback(cmd, copy);
        gpu.finish(cmd);
        auto file = std::string(argv[1]) + "-" + c.name + ".png";
        savePng(file.c_str(), size, copy);
        std::puts(file.c_str());
    }
    std::puts("Terrain adapted from © Kartverket (CC BY 4.0)");
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
