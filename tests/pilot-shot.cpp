#include "renderer.hpp"
#include "flight.hpp"
#include "contact.hpp"
#include "eyewear.hpp"
#include "framing.hpp"
#include "png.hpp"
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
using namespace fly;

namespace {
struct View {
    const char *name;
    V3 origin, target;
    double fov;
    bool cockpit{}, rig{}, pose{}, mirror{};
};

constexpr View views[]{
    {"shoulder", {0, .296, 1.473}, {0., -.232, 1.395}, 57},
    {"flight", {}, {}, 93.3686, true, false, true},
    {"tilt", {0., 10., 0.}, {}, 46., true, false, true},
    {"survey", {0., 0., 0.}, {}, 26., true, false, true, true},
    {"mirror", {0., 0., 0.}, {}, 8, true, false, true, true},
    {"check", {-124., 0., 0.}, {}, 77, true, false, true},
    {"checkR", {124., 0., 0.}, {}, 77, true, false, true},
    {"checkLow", {-124., -68., 0.}, {}, 77, true, false, true},
    {"checkHigh", {124., 76., 0.}, {}, 77, true, false, true},
    {"headset", {0., 0., 0.}, {}, 77, true, false, true},
    {"front", {0, .227, 1.52}, {0, -.238, 1.502}, 47},
    {"side", {-.340, -.234, 1.52}, {0, -.234, 1.495}, 62},
    {"gear", {-.317, .141, 1.395}, {0, -.188, 1.337}, 80},
    {"profile", {-.676, .157, 1.496}, {0, -.190, 1.413}, 44},
    {"portrait", {0, .24, 1.52}, {0, -.17, 1.52}, 52},
    {"visor", {.223, .139, 1.543}, {0, -.189, 1.518}, 36},
    {"mask", {.213, .093, 1.454}, {0, -.143, 1.423}, 29},
    {"filter", {-.199, .067, 1.438}, {-.024, -.114, 1.438}, 34},
    {"tub", {3, -49, 0}, {}, 48, true, true},
    {"jeans", {-13, -63, 0}, {}, 21, true, true},
    {"cloth", {-13, -63, 0}, {}, 7, true, true},
    {"zoom", {-13, -63, 0}, {}, 4, true, true},
    {"weave", {-13, -63, 0}, {}, .56251, true, true},
    {"buckle", {-10, -68, 0}, {}, 12, true, true},
    {"tape", {65, -62, 0}, {}, 8, true, true},
    {"wide", {3, -49, 0}, {}, 93.38, true, true},
    {"lip", {-10, -59, 0}, {}, 8, true, true},
    {"thread", {-10, -60, 0}, {}, 4, true, true},
    {"shin", {-13, -57, 0}, {}, 23, true, true},
    {"fold", {-.147, -.104, 1.154}, {-.147, .098, .938}, 38, true},
    {"lit", {-.122, .089, 1.21}, {-.145, .085, .94}, 37, true},
    {"pencil", {.141, .105, 1.18}, {.180, .078, .93}, 46, true},
    {"knee", {-11, -55, 0}, {}, 14, true, true},
    {"sling", {66, -63.5, 0}, {}, 65, true, true},
    {"optic", {-51, -59, 0}, {}, 45, true, true},
    {"back", {-121, -47, 0}, {}, 49, true, true},
    {"vest", {48, -74, 0}, {}, 25, true, true},
    {"strap", {-.048, .249, 1.18}, {-.075, -.130, 1.184}, 52},
    {"hook", {-.09, .102, 1.255}, {-.082, -.074, 1.231}, 39},
    {"pad", {.100, -.082, 1.484}, {.128, -.158, 1.325}, 39},
    {"clasp", {0, .127, 1.085}, {0, -.013, .959}, 62},
    {"hose", {.276, .112, 1.09}, {.110, -.110, 1.110}, 47},
    {"chart", wyvern::eye, wyvern::chartCentre, 18, true},
    {"panel", wyvern::eye, {-.055, .42, 1.155}, 56, true},
    {"hands", wyvern::eye, {0, .142, 1.005}, 63, true},
    {"pouch", {-.048, -.101, 1.27}, {-.125, .088, .952}, 46, true},
    {"glasses", wyvern::eye + V3{-.069, .021, .019}, {-.292, .056, 1.002}, 53, true},
    {"stick", wyvern::eye, {0, .145, 1.097}, 24, true},
    {"power", wyvern::eye, {-.292, .056, 1.002}, 25, true},
    {"lap", wyvern::eye, {0, -.004, .923}, 62, true},
    {"boots", {0, .186, .781}, {0, .513, .402}, 75, true},
    {"port", wyvern::portCamera, {0, -.238, 1.327}, 8},
    {"chase", {-.38, 1.86, 1.962}, {0, -.152, 1.354}, 28},
    {"rear", {-.68, -1.31, 1.854}, {0, -.152, 1.354}, 45}};
} // namespace

int main(int argc, char **argv) try {
    if (argc < 3) {
        throw std::runtime_error("pilot-shot OUTPUT_PREFIX VIEW... [options through "
                                 "PILOT_{ROLL,PITCH,YAW,POWER,BANK,SUN,WIDTH,HEIGHT,GLASSES}]");
    }
    auto number = [](const char *name, double fallback = 0.) {
        auto *s = std::getenv(name);
        return s ? std::atof(s) : fallback;
    };
    VkExtent2D size{uint32_t(number("PILOT_WIDTH", 768)), uint32_t(number("PILOT_HEIGHT", 768))};
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto a = launch({-4400, 9230, 995}, 0, 0, 0);
    a.pose = attitude(0, 0, rad(number("PILOT_BANK")));
    a.actuators.roll = number("PILOT_ROLL");
    a.actuators.pitch = number("PILOT_PITCH");
    a.actuators.yaw = number("PILOT_YAW");
    a.lever = a.power = number("PILOT_POWER", .5);
    for (int i = 2; i < argc; ++i) {
        std::string name = argv[i];
        auto view = std::find_if(std::begin(views), std::end(views),
                                 [&](View v) { return v.name == name; });
        if (view == std::end(views)) {
            throw std::runtime_error("Unknown view " + name);
        }
        Scene scene;
        scene.temporal = number("PILOT_GLASSES") != 0.;
        scene.sensor.automatic = scene.sensor.glasses = scene.temporal;
        scene.light.sun =
            orientation(rad(number("PILOT_SUN", -32)), rad(number("PILOT_ELEVATION", 43))).forward;
        scene.aircraft = airView(a, view->cockpit);
        scene.aircraft.clearance =
            std::max(0., a.location.z - contactHeight(field, a.location, {&renderer.contactLakes}));
        auto f = unit(view->target - view->origin);
        auto look = a.pose * attitude(std::atan2(f.x, f.y), std::asin(f.z));
        scene.camera = {a.location + a.pose * view->origin, look.axes(), rad(view->fov), .011};
        if (name == "portrait") {
            V3 at{number("PORTRAIT_X", view->origin.x), number("PORTRAIT_Y", view->origin.y),
                  number("PORTRAIT_Z", view->origin.z)};
            look = a.pose * attitude(rad(number("PORTRAIT_YAW", 180)), rad(number("PORTRAIT_TILT")),
                                     rad(number("PORTRAIT_ROLL")));
            scene.camera = {a.location + a.pose * at, look.axes(),
                            rad(number("PORTRAIT_FOV", view->fov)), .011};
        }
        if (view->rig) {
            scene.camera = eyewear::view(scene.aircraft, rad(view->fov), rad(view->origin.x),
                                         rad(view->origin.y + 6.5));
        }
        // Same flight sample for the observer and for a mirror close-up.
        // The latter aims the diagnostic camera at the glass without moving
        // the eye. A player turning far enough loses sight of the mirror.
        if (view->pose || std::getenv("PILOT_LOOK")) {
            double yaw = rad(number("PILOT_LOOK", view->origin.x));
            double tilt = rad(number("PILOT_TILT", view->origin.y));
            HeadMotion head(yaw, tilt);
            head.advance(a, a, yaw, tilt, true, 2.);
            scene.aircraft.pilot = seated::solve(head, {}, head.turn.value);
            if (view->pose) {
                scene.camera = eyewear::mounted(scene.aircraft, rad(view->fov));
                if (view->mirror) {
                    V3 to = scene.aircraft.centre +
                            scene.aircraft.axes.world(wyvern::mirrorCentre) - scene.camera.eye;
                    auto direction = unit(scene.aircraft.axes.local(to));
                    scene.camera.axes = (a.pose * attitude(std::atan2(direction.x, direction.y),
                                                           std::asin(direction.z)))
                                            .axes();
                }
            }
        }
        int frames = scene.temporal ? 12 : 1;
        if (scene.temporal) {
            renderer.optics.prime();
        }
        for (int j = 0; j < frames; ++j) {
            scene.time = j / 120.;
            auto cmd = gpu.begin();
            renderer.record(cmd, j % framesInFlight, field, scene);
            if (j + 1 == frames) {
                renderer.final.readback(cmd, copy);
            }
            gpu.finish(cmd);
        }
        if (scene.temporal) {
            std::printf("%s AF %.4f 1/m exposure %.6f\n", name.c_str(),
                        renderer.optics.focusDiopter(), renderer.optics.exposure.gain);
        }
        auto path = std::string(argv[1]) + name + ".png";
        savePng(path.c_str(), size, copy);
        std::printf("%s · terrain adapted from © Kartverket (CC BY 4.0)\n", path.c_str());
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
