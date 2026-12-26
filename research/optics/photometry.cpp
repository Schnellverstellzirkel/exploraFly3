#include "probe.hpp"
#include "png.hpp"
#include "views.hpp"
#include "wyvern.hpp"
#include "flight.hpp"
#include "eyewear.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <stdexcept>
#include <string>

using namespace fly;
using namespace fly::research;

namespace {
View take(std::string_view id) {
    if (id == "olden" || id == "vatn" || id == "tafjord") {
        return reference(id);
    }
    Scene state;
    auto &camera = state.camera;
    bool glasses = id.starts_with("eye");
    if (glasses) {
        id.remove_prefix(3);
    }
    if (id == "inside" || id == "level" || id == "panel" || id == "sun" || id == "left" ||
        id == "lowsun" || id == "shade") {
        bool study = id == "inside";
        auto flight =
            launch({-4400, 9230, 2000}, rad(116), rad(study ? -3. : 0.), rad(study ? 26. : 0.));
        flight.rotorPhase = rad(13.);
        state.aircraft = airView(flight, true);
        bool low = id == "lowsun" || id == "shade";
        state.light.sun = orientation(rad(id == "sun" || low ? 92. : 25.), rad(low           ? 3.
                                                                               : id == "sun" ? 11.
                                                                                             : 37.))
                              .forward;
        state.density = 195;
        if (!study) {
            state.weather.cover = 0;
        }
        double pan = rad(id == "left" ? -70. : 0.);
        bool panel = id == "panel" || id == "shade";
        if (glasses) {
            camera = eyewear::view(state.aircraft, eyewear::field(16. / 9.), pan,
                                   panel ? rad(-26.5) : 0.);
        } else {
            camera = cockpitCamera(flight, study ? rad(65) : actionFov(16. / 9., rad(68)));
            camera.axes = (flight.pose * attitude(pan, rad(panel   ? -33.
                                                           : study ? -6.5
                                                                   : -2.)))
                              .axes();
        }
        VkExtent2D size = study ? VkExtent2D{1920, 1080} : VkExtent2D{1280, 720};
        return {"assets/fjord.efh", size, state};
    }
    if (id == "bank") {
        camera.eye = {4627.174, -7488.68, 2013.596};
        camera.axes = orientation(rad(311.883), rad(-3.23), rad(22.078));
        camera.verticalFov = rad(91.883915);
        state.weather.base = 2070.;
        state.weather.cover = .22;
        state.light = {orientation(rad(220), rad(47)).forward, 12};
        auto *map = std::getenv("OPTICS_TAFJORD");
        return {map ? map : "assets/tafjord.efh", {719, 1280}, state};
    }
    if (id != "cockpit" && id != "fin" && id != "glare") {
        throw std::runtime_error("Unknown view");
    }
    auto &body = state.aircraft;
    body.visible = true;
    body.axes = orientation(rad(113), rad(-3), rad(18));
    body.centre = {-4400, 9230, 120};
    body.cockpit = id == "cockpit";
    V3 mount = body.cockpit ? wyvern::eye : V3{.1, -5.75, 3.28};
    camera.eye = body.centre + body.axes.world(mount);
    camera.axes = body.axes;
    camera.verticalFov = actionFov(16. / 9.);
    camera.nearPlane = .03;
    state.light.sun = orientation(rad(175), rad(35)).forward;
    if (id == "glare") {
        state.light.sun = orientation(rad(120), rad(11)).forward;
    }
    return {"assets/fjord.efh", {1024, 576}, state};
}

void report(const char *label, F4 v) {
    printf("%s %.7f %.7f %.7f %.7f\n", label, v.x, v.y, v.z, v.w);
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 3 || argc > 5) {
        throw std::runtime_error(
            "optics-photometry "
            "olden|vatn|tafjord|bank|inside|level|panel|left|sun|cockpit|fin|"
            "glare|eye{level,panel,left,sun,lowsun,shade} output-base [frames [auto]]");
    }
    auto view = take(argv[1]);
    std::string base = argv[2];
    int frames = argc > 3 ? std::atoi(argv[3]) : 1;
    if (frames < 1 || frames > 600) {
        throw std::runtime_error("Expected 1..600 frames");
    }
    auto &scene = view.scene;
    scene.sensor.automatic = argc > 4 && std::atoi(argv[4]) != 0;
    auto size = view.extent;
    Terrain field;
    field.load({&view.map, 1}, 1);
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Radiance linear;
    linear.create(gpu, renderer.hdr);
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);

    auto source = renderer.sky.frame(scene.camera, double(size.width) / size.height, scene.light);
    printf("width %u height %u frames %d\n", size.width, size.height, frames);
    report("sun", source.sun);
    report("direct", source.direct);
    report("ambient", source.ambient);
    bool still = std::getenv("OPTICS_PRIME");
    for (int i = 0; i < frames; ++i) {
        auto cmd = gpu.begin();
        scene.time = still ? 0. : i / 60.;
        if (still && i == int(framesInFlight)) {
            renderer.optics.prime();
        }
        renderer.record(cmd, uint32_t(i) % framesInFlight, field, scene);
        if (!i) {
            linear.read(cmd);
        }
        if (i == frames - 1) {
            renderer.final.readback(cmd, copy);
        }
        gpu.finish(cmd);
        if (i == 0 || i == frames - 1 || std::getenv("OPTICS_SIGNAL")) {
            auto e = renderer.optics.exposure;
            printf("frame %d gain %.8f shutter %.9f ISO %.3f ND %.8f compression %.8f\n", i, e.gain,
                   e.shutter, e.iso, e.transmission, double(e.compression));
        }
        double turn = still ? 0. : scene.aircraft.rpm * (2 * pi / 3600.);
        scene.aircraft.frontAngle += turn;
        scene.aircraft.rearAngle -= turn;
    }
    std::ofstream out(base + ".f32", std::ios::binary);
    out.write(static_cast<const char *>(linear.raw.ptr), std::streamsize(linear.raw.size));
    if (!out) {
        throw std::runtime_error("Can’t write measurement");
    }
    savePng((base + ".png").c_str(), size, copy);
    printf("Terrain adapted from © Kartverket under CC BY 4.0\n");
} catch (const std::exception &error) {

    std::fprintf(stderr, "%s\n", error.what());
    return 2;
}
