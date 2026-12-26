// Offscreen comparison from the current production cockpit seat. The camera
// and body attitudes are measured separately, so a camera roll is allowed.
#include "mount.hpp"
#include "flight.hpp"
#include "png.hpp"
#include "renderer.hpp"
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace {
using namespace fly;
AirView atTrim(Point eye, Rotation body, V3 offset) {
    // launch() takes the flight path. Its trim solver adds the angle of attack.
    // Invert this relation to preserve the measured seat and body pose while
    // using the live instruments, speed, engine power and propeller speed.
    Point centre = eye - body * offset;
    double alpha = 0;
    for (int i = 0; i < 12; ++i) {
        Axes path = (body * spin(east * -alpha)).axes();
        V3 f = path.forward;
        auto state = launch(centre, std::atan2(f.x, f.y), std::asin(f.z),
                            std::atan2(-path.right.z, path.up.z));
        if (norm2((state.pose.inverse() * body).vector()) < 1.e-20) {
            std::printf("Trim · %.1f m/s · %.1f rpm · %.1f%% power\n", state.speed, state.rpm,
                        state.power * 100.);
            return airView(state, true);
        }
        alpha = state.alpha;
    }
    throw std::runtime_error("Aircraft trim did not converge");
}
} // namespace

int main(int argc, char **argv) try {
    using namespace fly;
    if (argc != 13 && argc != 16) {
        throw std::invalid_argument(
            "bank-view MAP OUT x y z heading pitch bank vfov sunHeading sunPitch density "
            "[bodyHeading bodyPitch bodyBank]");
    }
    auto value = [&](int i) {
        char *end{};
        double x = std::strtod(argv[i], &end);
        if (!end || end == argv[i] || *end || !std::isfinite(x)) {
            throw std::invalid_argument("Invalid camera parameter");
        }
        return x;
    };
    Scene scene;
    scene.camera = {{value(3), value(4), value(5)},
                    orientation(rad(value(6)), rad(value(7)), rad(value(8))),
                    rad(value(9))};
    scene.light.sun = orientation(rad(value(10)), rad(value(11))).forward;
    scene.density = value(12);
    Terrain field;
    field.loadSurvey(argv[1]);
    if (argc == 16) {
        auto rig = mount(Mount::cockpit);
        auto &body = scene.aircraft;
        auto pose = attitude(rad(value(13)), rad(value(14)), rad(value(15)));
        body = atTrim(scene.camera.eye, pose, rig.position);
        body.clearance = body.centre.z - field.ground(body.centre);
        scene.camera.nearPlane = rig.nearPlane;
    }
    constexpr VkExtent2D size{719, 1280};
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto cmd = gpu.begin();
    int patches = renderer.record(cmd, 0, field, scene);
    renderer.final.readback(cmd, copy);
    gpu.finish(cmd);
    savePng(argv[2], size, copy);
    std::printf("%d terrain patches · %.1f m clearance · terrain adapted from ©Kartverket\n",
                patches, scene.camera.eye.z - field.ground(scene.camera.eye));
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
