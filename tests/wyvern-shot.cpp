#include "renderer.hpp"
#include "eyewear.hpp"
#include "flight.hpp"
#include "png.hpp"
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string_view>
using namespace fly;

namespace {
// A framing is a physical camera position relative to the live aircraft.
// Narrow lenses give nearly orthographic side/plan studies, with no crop.
struct Framing {
    std::string_view name;
    VkExtent2D extent;
    V3 target;
    double azimuth, elevation, range, fov;
    bool cockpit{}, stopped{};
};

constexpr Framing studies[]{{"flight", {1280, 720}, {0, -.55, 0}, 128, -11, 22, 25},
                            {"chase", {1920, 1080}, {0, -.30, .72}, -27, -9, 17, 45},
                            {"fin", {960, 540}, wyvern::finCamera, 0, -12, 0, 60.440385},
                            {"port", {960, 540}, wyvern::portCamera, 90, 8, 0, 60.440385},
                            {"eye", {960, 540}, {}, 0, -6.5, 0, 60.440385, true},
                            {"seat", {1280, 960}, {}, 180, 0, 0, 65, true},
                            {"seat-side", {1280, 960}, {}, 140, -8, 0, 65, true},
                            {"lap", {1280, 960}, {}, -38, -62, 0, 52, true},
                            {"mirror-close", {1280, 720}, {}, -5.3, 13.15, 0, 2.5, true},
                            {"mirror-tail", {1280, 720}, {}, -5.3, 11., 0, 2., true},
                            {"mirror", {792, 360}, {}, -5.3, 13.15, 0, 8.5, true},
                            {"specs", {1280, 720}, {}, 0., -6.5, 0, 37.85, true},
                            {"specs-mirror", {792, 360}, {}, 2.8, 11.6, 0, 8.7, true},
                            {"joint", {1056, 594}, {-1.40, 1.50, -.49}, 180, -5, .61, 25},
                            {"profile", {952, 400}, {0, -.69, .55}, 90, 0, 100, 3.407, false, true},
                            {"formation", {952, 480}, {0, -.69, .50}, -71, 10, 46, 8.35},
                            {"plan", {960, 960}, {0, -.69, .24}, 0, -89.99, 90, 9.1, false, true},
                            {"belly", {960, 960}, {0, -.69, .24}, 0, 89.99, 90, 9.1, false, true},
                            {"nose", {960, 540}, {0, 4.35, 0}, 156, -9, 6.3, 36, false, true},
                            {"prop", {960, 540}, {0, 4.35, 0}, 156, -9, 6.3, 36},
                            {"pipe", {720, 480}, {-.77, -.88, -.11}, 58, -8, 3.6, 21},
                            {"fold", {720, 480}, {-3.1, -.28, -.43}, 120, -33, 3.8, 43},
                            {"mark", {720, 480}, {-.53, -2.14, .36}, 90, 0, 4, 22},
                            {"codes", {720, 480}, {-.64, 3.13, .14}, 93, -5, 3.6, 21},
                            {"serial", {720, 400}, {-.42, -3.49, .025}, 78, -4, 4.7, 22},
                            {"tail", {720, 480}, {-.2, -5.64, 1.3}, 40, -15, 6.1, 42},
                            {"controls", {960, 540}, {0., -5.93, .93}, 24, -23, 9.1, 32},
                            {"brakes", {960, 540}, {-3.51, -.81, -.48}, 19, -15, 4., 34},
                            {"airfoil", {960, 540}, {4.65, -.458, -.39}, -33, -22, 4.2, 35},
                            {"pilot", {800, 512}, {-.15, -.02, 1.32}, 115, -9, 2.4, 28},
                            {"portrait", {719, 1280}, {}, 2, -6.5, 0, 73, true},
                            {"inside", {1920, 1080}, {}, 0, -6.5, 0, 65, true},
                            {"gauges", {960, 640}, {}, 0, -36, 0, 38, true},
                            {"left", {768, 768}, {}, -49, -47, 0, 50, true},
                            {"right", {768, 768}, {}, 49, -47, 0, 50, true},
                            {"over", {960, 600}, {}, -92, -28, 0, 55, true}};

void timing(const Gpu &gpu, Renderer &renderer, const Terrain &field, Scene scene, int frames) {
    Frames queue;
    queue.create(gpu, true);
    std::vector<double> shadow, colour;
    int warm = 40;
    auto collect = [&](const Times &t) {
        for (uint32_t j = 0; j < t.count; j++) {
            auto tag = std::string_view(t.names[j]);
            if (tag == "Wyvern") {
                colour.push_back(t.ms[j]);
            }
            if (tag == "hull shadow") {
                shadow.push_back(t.ms[j]);
            }
        }
    };
    for (int i = 0; i < warm + frames; i++) {
        auto &slot = queue.slots[i % framesInFlight];
        slot.wait();
        if (i >= warm + int(framesInFlight)) {
            collect(slot.report);
        }
        scene.time = i / 240.;
        auto cmd = slot.begin();
        double angle = std::fmod(scene.time * scene.aircraft.rpm * pi / 30., 2 * pi);
        scene.aircraft.frontAngle = angle;
        scene.aircraft.rearAngle = wyvern::rearOffset - angle;
        renderer.record(cmd, slot.index, field, scene, &slot);
        slot.submit();
    }
    queue.drain();
    for (auto &slot : queue.slots) {
        collect(slot.report);
    }
    auto report = [&](const char *name, std::vector<double> &times) {
        if (times.size() != size_t(frames)) {
            throw std::runtime_error("Missing aircraft timestamps");
        }
        std::sort(times.begin(), times.end());
        printf("%s · %zu frames · median %.4f ms · p95 %.4f ms\n", name, times.size(),
               times[times.size() / 2], times[(times.size() - 1) * 95 / 100]);
    };
    report("cast", shadow);
    report("draw", colour);
}

// Automatic exposure consumes the previous frame slot's metering data.
// Evaluate a static camera after three seconds of live sensor history.
void settle(const Gpu &gpu, Renderer &renderer, const Terrain &field, Scene &scene) {
    constexpr int frames = 180;
    constexpr double hz = 60.;
    Frames queue;
    queue.create(gpu, false);
    auto &craft = scene.aircraft;
    double phase = craft.frontAngle;
    scene.sensor.automatic = true;
    scene.temporal = true;
    for (int i = 0; i < frames; i++) {
        auto &slot = queue.slots[i % framesInFlight];
        slot.wait();
        scene.time = i / hz;
        craft.frontAngle =
            std::remainder(phase + (i - frames) / hz * craft.rpm * pi / 30., 2. * pi);
        craft.rearAngle = wyvern::rearOffset - craft.frontAngle;
        renderer.record(slot.begin(), slot.index, field, scene, &slot);
        slot.submit();
    }
    queue.drain();
    scene.time = frames / hz;
    craft.frontAngle = phase;
    craft.rearAngle = wyvern::rearOffset - phase;
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 3) {
        throw std::runtime_error("wyvern-shot FILE VIEW [scale [frames [x y height heading pitch "
                                 "roll sunHeading sunPitch [pitchAxis rollAxis yawAxis brake]]]]");
    }
    auto number = [&](int i, double fallback) { return argc > i ? std::atof(argv[i]) : fallback; };
    auto view = std::find_if(std::begin(studies), std::end(studies),
                             [&](const auto &v) { return v.name == argv[2]; });
    if (view == std::end(studies)) {
        throw std::runtime_error("Unknown aircraft view");
    }
    int scale = int(number(3, 1)), frames = int(number(4, 0));
    if (scale < 1 || scale > 4 || frames < 0 || (frames > 0 && frames < 4) || frames > 2000) {
        throw std::runtime_error("Invalid scale or timing count");
    }
    VkExtent2D size{view->extent.width * scale, view->extent.height * scale};
    Scene scene;
    Point origin{number(5, -4400), number(6, 9230), number(7, view->cockpit ? 2000 : 950)};
    double heading = rad(number(8, 116)), pitch = rad(number(9, view->cockpit ? -3. : 0.)),
           roll = rad(number(10, view->cockpit ? 26. : 0.));
    auto frame = launch(origin, heading, pitch, roll);
    if (!view->cockpit) {
        frame.pose = attitude(heading, pitch, roll);
    }
    frame.rotorPhase = rad(13.);
    scene.aircraft = airView(frame, view->cockpit);
    if (const char *value = std::getenv("WYVERN_BOOST")) {
        scene.aircraft.boost = std::clamp(std::atof(value), 0., 1.);
    }
    auto &controls = scene.aircraft.controls;
    controls.pitch =
        std::clamp(number(13, view->name == "controls" ? 1. : controls.pitch), -1., 1.);
    controls.roll = std::clamp(number(14, view->name == "airfoil" ? 1. : controls.roll), -1., 1.);
    controls.yaw = std::clamp(number(15, view->name == "controls" ? .85 : controls.yaw), -1., 1.);
    controls.brake = std::clamp(number(16, view->name == "brakes" ? 1. : controls.brake), 0., 1.);
    if (view->stopped) {
        scene.aircraft.rpm = 0;
    }
    scene.light.sun = orientation(rad(number(11, 25)), rad(number(12, 37))).forward;
    scene.density = 195;
    auto look = frame.pose * attitude(rad(view->azimuth), rad(view->elevation));
    scene.camera = cockpitCamera(frame, rad(view->fov));
    scene.camera.axes = look.axes();
    if (view->name == "specs") {
        scene.camera =
            eyewear::view(scene.aircraft, eyewear::field(double(size.width) / size.height));
    } else if (view->name.starts_with("specs-")) {
        scene.camera.eye = eyewear::view(scene.aircraft, scene.camera.verticalFov).eye;
    }
    if (!view->cockpit) {
        scene.camera.eye =
            origin + frame.pose * view->target - scene.camera.axes.forward * view->range;
        if (view->name == "fin") {
            scene.camera.nearPlane = .045;
        } else if (view->name == "port") {
            scene.camera = mount(Mount::port).camera(scene.aircraft, rad(view->fov));
        }
    }
    Gpu gpu;
    auto rear = rearProjection(scene.camera, scene.aircraft, size);
    std::printf("Rear viewport %u × %u at %.6f degrees\n", rear.extent.width, rear.extent.height,
                deg(rear.camera.verticalFov));
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    renderer.create(gpu, field, size);
    if (std::getenv("WYVERN_AUTO")) {
        settle(gpu, renderer, field, scene);
    }
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto cmd = gpu.begin();
    renderer.record(cmd, 0, field, scene);
    renderer.final.readback(cmd, copy);
    gpu.finish(cmd);
    savePng(argv[1], size, copy);
    printf("%s %ux%u · terrain adapted from © Kartverket (CC BY 4.0)\n", argv[1], size.width,
           size.height);
    if (frames) {
        timing(gpu, renderer, field, scene, frames);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
