#include "renderer.hpp"
#include "flight.hpp"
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
    bool cockpit{};
};

constexpr View views[]{{"front", {0, .227, 1.52}, {0, -.238, 1.502}, 47},
                       {"side", {-.340, -.234, 1.52}, {0, -.234, 1.495}, 62},
                       {"gear", {-.317, .141, 1.395}, {0, -.188, 1.337}, 80},
                       {"profile", {-.676, .157, 1.496}, {0, -.190, 1.413}, 44},
                       {"visor", {.223, .139, 1.543}, {0, -.189, 1.518}, 36},
                       {"mask", {.213, .093, 1.454}, {0, -.143, 1.423}, 29},
                       {"filter", {-.199, .067, 1.438}, {-.024, -.114, 1.438}, 34},
                       {"strap", {-.048, .249, 1.18}, {-.075, -.130, 1.184}, 52},
                       {"hands", wyvern::eye, {0, .142, 1.005}, 63, true},
                       {"pouch", {-.048, -.101, 1.27}, {-.125, .088, .952}, 46, true},
                       {"glasses", wyvern::eye+V3{-.069,.021,.019}, {-.292, .056,1.002},53,true},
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
                                 "PILOT_{ROLL,PITCH,YAW,POWER,BANK,SUN}]");
    }
    auto number = [](const char *name, double fallback = 0.) {
        auto *s = std::getenv(name);
        return s ? std::atof(s) : fallback;
    };
    VkExtent2D size{768, 768};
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
        scene.temporal = false;
        scene.light.sun = orientation(rad(number("PILOT_SUN", -32)), rad(43)).forward;
        scene.aircraft = airView(a, view->cockpit);
        auto f = unit(view->target - view->origin);
        auto look = a.pose * attitude(std::atan2(f.x, f.y), std::asin(f.z));
        scene.camera = {a.location + a.pose * view->origin, look.axes(), rad(view->fov), .011};
        auto cmd = gpu.begin();
        renderer.record(cmd, 0, field, scene);
        renderer.final.readback(cmd, copy);
        gpu.finish(cmd);
        auto path = std::string(argv[1]) + name + ".png";
        savePng(path.c_str(), size, copy);
        std::printf("%s · terrain adapted from © Kartverket (CC BY 4.0)\n", path.c_str());
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
