#include "mount.hpp"
#include <string_view>
#include "renderer.hpp"
#include "png.hpp"
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
using namespace fly;

int main(int argc, char **argv) try {
    if (argc < 2) {
        throw std::runtime_error("look FILE [x y height heading pitch roll sunHeading sunPitch fov "
                                 "width density exposure height region [bearing elevation bank "
                                 "range propAngle rpm mount]]");
    }
    Scene state;
    auto num = [&](int i, double def) { return i < argc ? atof(argv[i]) : def; };
    state.camera = {{num(2, 7200), num(3, 9690), num(4, 680)},
                    orientation(rad(num(5, -66)), rad(num(6, -12)), rad(num(7, 0))),
                    rad(num(10, 53))};
    state.light.sun = orientation(rad(num(8, 238)), rad(num(9, 25))).forward;
    state.density = num(12, 168);
    state.light.exposure = num(13, 12);
    auto width = uint32_t(num(11, 1024));
    if (width < 32 || width > 8192) {
        throw std::runtime_error("Bad width");
    }
    auto height = uint32_t(num(14, 9 * width / 16));
    if (height < 18 || height > 8192) {
        throw std::runtime_error("Bad height");
    }
    VkExtent2D size{width, height};
    if (argc > 16) {
        auto &a = state.aircraft;
        a.visible = true;
        a.centre = state.camera.eye;
        a.axes = orientation(rad(num(16, 0)), rad(num(17, 0)), rad(num(18, 0)));
        state.camera.eye = a.centre - state.camera.axes.forward * num(19, 22);
        a.frontAngle = rad(num(20, 14));
        a.rearAngle = rad(42 - num(20, 14));
        a.rpm = num(21, 0);
        if (argc > 22) {
            std::string_view name = argv[22];
            auto location = name == "fin"         ? Mount::fin
                            : name == "port"      ? Mount::port
                            : name == "starboard" ? Mount::starboard
                                                  : Mount::cockpit;
            if (location == Mount::cockpit && name != "cockpit") {
                throw std::invalid_argument("Unknown camera mount");
            }
            a.cockpit = location == Mount::cockpit;
            state.camera = mount(location).camera(a, state.camera.verticalFov, rad(num(23, 0)),
                                                  rad(num(24, 0)));
        }
    }
    Gpu gpu;
    gpu.open();
    Terrain field;
    if (argc > 15) {
        field.load({argv + 15, 1}, 1);
    } else {
        field.loadFjord();
    }
    Renderer renderer;
    renderer.create(gpu, field, size);
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto cmd = gpu.begin();
    int patches = renderer.record(cmd, 0, field, state);
    renderer.final.readback(cmd, copy);
    gpu.finish(cmd);
    savePng(argv[1], size, copy);
    printf("%d patches · %.1f m clearance · terrain adapted from ©Kartverket\n", patches,
           state.camera.eye.z - field.ground(state.camera.eye));
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
