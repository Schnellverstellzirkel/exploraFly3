#include "eyewear.hpp"
#include "flight.hpp"
#include "png.hpp"
#include "views.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
using namespace fly;

namespace {
double transition(double t, double a, double b) {
    double x = std::clamp((t - a) / (b - a), 0., 1.);
    return x * x * x * (10 + x * (6 * x - 15));
}

Scene viewpoint(double t, bool bank, bool glasses) {
    Scene scene = reference("olden").scene;
    scene.sensor = {.automatic = true, .glasses = glasses};
    scene.time = t;
    scene.light.sun = orientation(rad(-32), rad(43)).forward;
    if (bank) {
        // One observer at the roadside, looking from the open valley under
        // the canopy. No cut or teleport during either transition.
        double weight = transition(t, .25, .95) - transition(t, 2., 2.55);
        scene.camera = {{3982.55, 1424.33, 4.087},
                        orientation(rad(100 + 162 * weight), rad(17. - 26. * weight)),
                        rad(58)};
    } else {
        double panel = transition(t, .25, .70) - transition(t, 2., 2.26);
        double snow = transition(t, 2., 2.26) - transition(t, 3.55, 3.86);
        auto craft = launch({-4400, 9230, 995}, 0, 0, 0);
        craft.pose = attitude(0, 0, 0);
        scene.aircraft = airView(craft, true);
        scene.aircraft.clearance = 900.;
        double tilt = rad(-31 * panel + 14 * snow);
        HeadMotion head(0, tilt);
        head.advance(craft, craft, 0, tilt, true, 2.);
        scene.aircraft.pilot = seated::solve(head, {}, head.turn.value);
        scene.camera = eyewear::mounted(scene.aircraft, rad(68));
    }
    return scene;
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 2 || argc > 5) {
        throw std::runtime_error("sight OUTPUT_DIRECTORY [frequency [width [all]]]");
    }
    const std::filesystem::path dir(argv[1]);
    std::filesystem::create_directories(dir);
    int rate = argc > 2 ? std::atoi(argv[2]) : 30, width = argc > 3 ? std::atoi(argv[3]) : 960;
    if (rate < 12 || rate > 240 || width < 256 || width > 3840) {
        throw std::runtime_error("Expected 12..240 Hz, 256..3840px");
    }
    VkExtent2D size{unsigned(width), unsigned(width * 9 / 16)};
    Gpu gpu;
    gpu.open();
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    puts("path,mode,frame,time,gain,compression,focus");
    for (bool bank : {false, true}) {
        Terrain field;
        if (bank) {
            auto ref = reference("olden");
            field.load({&ref.map, 1}, 1);
        } else {
            field.loadFjord();
        }
        Renderer renderer;
        renderer.create(gpu, field, size);
        for (bool glasses : {false, true}) {
            const char *path = bank ? "forest" : "panel", *mode = glasses ? "f4" : "eye";
            renderer.optics.reset();
            renderer.optics.prime();
            for (int i = -12; i <= rate * 4; ++i) {
                double t = double(i) / rate;
                Scene scene = viewpoint(t, bank, glasses);
                bool read = argc == 5;
                for (int p : {0, 500, 700, 1100, 1900, 2200, 2260, 2350, 2600, 3000, 3500, 4000}) {
                    read |= i == (p * rate + 500) / 1000;
                }
                read &= i >= 0;
                auto cmd = gpu.begin();
                renderer.record(cmd, uint32_t(i + 12) % framesInFlight, field, scene);
                if (read) {
                    renderer.final.readback(cmd, copy);
                }
                gpu.finish(cmd);
                if (i < 0) {
                    continue;
                }
                Exposure e = renderer.optics.exposure;
                printf("%s,%s,%d,%.8f,%.8f,%.8f,%.8f\n", path, mode, i, t, e.gain, e.compression,
                       renderer.optics.focusDiopter());
                if (read) {
                    char name[96];
                    std::snprintf(name, sizeof(name), "%s-%s-%04d.png", path, mode, i);
                    savePng((dir / name).c_str(), size, copy);
                }
            }
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
