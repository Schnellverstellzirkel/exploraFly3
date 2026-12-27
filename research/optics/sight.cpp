#include "eyewear.hpp"
#include "probe.hpp"
#include "flight.hpp"
#include "png.hpp"
#include "views.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <vector>
#include <string_view>
using namespace fly;

namespace {
// Count in scene space so changes to the display transform cannot
// silently move the goalposts. This readback is confined to the lab.
void report(const research::Radiance &probe, const char *path, int i) {
    std::vector<double> field[2];
    auto sample = static_cast<const F4 *>(probe.raw.ptr);
    unsigned count = probe.dims.width * probe.dims.height;
    for (unsigned j = 0; j < count; ++j) {
        auto pixel = sample[j];
        double x = dot(pixel.xyz(), {.2126, .7152, .0722});
        field[pixel.w < 0].push_back(x);
    }
    for (int j : {0, 1}) {
        auto &levels = field[j];
        if (levels.empty()) {
            continue;
        }
        std::sort(levels.begin(), levels.end());
        printf("linear,%s,%d,%s,%.4f", path, i, j ? "panel" : "exterior",
               double(levels.size()) / count);
        for (double q : {.02, .1, .25, .5, .75, .9, .98}) {
            printf(",%.6f", levels[size_t(q * levels.size())]);
        }
        puts("");
    }
}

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
        throw std::runtime_error("sight OUTPUT_DIRECTORY [frequency [width [eye|f4|all]]]");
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
    std::string_view sequence = argc == 5 ? argv[4] : "";
    if (!sequence.empty() && sequence != "eye" && sequence != "f4" && sequence != "all") {
        throw std::runtime_error("Unknown sequence");
    }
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
        research::Radiance probe;
        probe.create(gpu, renderer.hdr);
        for (bool glasses : {false, true}) {
            const char *path = bank ? "forest" : "panel", *mode = glasses ? "f4" : "eye";
            if (!sequence.empty() && sequence != "all" && sequence != mode) {
                continue;
            }
            renderer.optics.reset();
            renderer.optics.prime();
            for (int i = -12; i <= rate * 4; ++i) {
                double t = double(i) / rate;
                Scene scene = viewpoint(t, bank, glasses);
                bool key = false;
                for (int p : {0, 500, 700, 1100, 1900, 2200, 2260, 2350, 2600, 3000, 3500, 4000}) {
                    key |= i == (p * rate + 500) / 1000;
                }
                bool read = i >= 0 && (key || !sequence.empty());
                auto cmd = gpu.begin();
                renderer.record(cmd, uint32_t(i + 12) % framesInFlight, field, scene);
                if (read) {
                    renderer.final.readback(cmd, copy);
                    if (!glasses && key) {
                        probe.read(cmd);
                    }
                }
                gpu.finish(cmd);
                if (i < 0) {
                    continue;
                }
                Exposure e = renderer.optics.exposure;
                printf("%s,%s,%d,%.8f,%.8f,%.8f,%.8f\n", path, mode, i, t, e.gain, e.compression,
                       renderer.optics.focusDiopter());
                if (read) {
                    if (!glasses && key) {
                        report(probe, path, i);
                    }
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
