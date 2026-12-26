#include "renderer.hpp"
#include "eyewear.hpp"
#include "flight.hpp"
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string_view>

using namespace fly;

namespace fly {
int rearTestMode;
}

constexpr int modes = 3;
using Measures = std::array<double, modes>;

void report(std::vector<double> x, const char *name) {
    std::sort(x.begin(), x.end());
    std::printf("  %s · %.2f / %.2f / %.2f µs\n", name, x[x.size() / 2],
                x[(x.size() - 1) * 95 / 100], x[(x.size() - 1) * 99 / 100]);
}

int main(int argc, char **argv) {
    int groups = argc > 1 ? std::atoi(argv[1]) : 100;
    bool wide = argc > 2 && std::string_view(argv[2]) == "inside";
    bool boost = argc > 2 && std::string_view(argv[2]) == "boost";
    if (groups < 6 || groups > 1000) {
        return 1;
    }
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    renderer.create(gpu, field, {1920, 1080});
    Scene scene;
    auto aircraft = launch({-4400, 9230, 2000}, rad(116), rad(-3), rad(26));
    scene.aircraft = airView(aircraft, true);
    scene.light.sun = orientation(rad(25), rad(37)).forward;
    scene.camera =
        wide ? cockpitCamera(aircraft) : eyewear::view(scene.aircraft, eyewear::field(16. / 9.));
    if (boost) {
        scene.aircraft.cockpit = false;
        auto axes = (aircraft.pose * attitude(rad(128.), rad(-11.))).axes();
        scene.camera = {aircraft.location + aircraft.pose * V3{0., -.55, 0.} - axes.forward * 22.,
                        axes, rad(25.), .035};
    }
    scene.temporal = false;
    scene.density = 195;
    Frames queue;
    queue.create(gpu, true);
    constexpr int warm = 36;
    auto mode = [](int i) {
        constexpr int sequence[]{0, 1, 2, 2, 1, 0, 1, 2, 0, 0, 2, 1, 2, 0, 1, 1, 0, 2};
        return sequence[i % 18];
    };
    std::vector<Measures> results(groups), shadows(groups);
    for (int i = 0; i < warm + modes * groups + int(framesInFlight); i++) {
        auto &slot = queue.slots[i % framesInFlight];
        slot.wait();
        int measured = i - int(framesInFlight);
        if (measured >= warm) {
            for (uint32_t k = 0; k < slot.report.count; k++) {
                auto tag = std::string_view(slot.report.names[k]);
                if (tag != "Wyvern" && tag != "hull shadow") {
                    continue;
                }
                auto &measurements = tag == "Wyvern" ? results : shadows;
                measurements[(measured - warm) / modes][mode(measured)] = 1000. * slot.report.ms[k];
            }
        }
        if (i >= warm + modes * groups) {
            continue;
        }
        scene.time = double(i / modes) / 240.;
        auto &craft = scene.aircraft;
        craft.frontAngle = std::fmod(aircraft.rpm * pi / 30. * scene.time, 2. * pi);
        craft.rearAngle = wyvern::rearOffset - craft.frontAngle;
        craft.controls.roll = .6 * std::sin(scene.time * 12.);
        craft.controls.pitch = .4 * std::cos(scene.time * 8.);
        rearTestMode = boost ? 2 : mode(i);
        craft.boost = boost ? .5 * mode(i) : 0.;
        auto cmd = slot.begin();
        renderer.record(cmd, slot.index, field, scene, &slot);
        slot.submit();
    }
    auto label = boost ? "Boost" : "Rear";
    std::printf("%s · %d × %d · 1920×1080 %s · p50 / p95 / p99\n", label, groups, modes,
                boost  ? "airframe"
                : wide ? "inside"
                       : "eyewear");
    auto summary = [&](const std::vector<Measures> &data) {
        std::vector<double> metrics[modes], delta[modes];
        for (auto timings : data) {
            for (int i = 0; i < modes; i++) {
                if (timings[i] <= 0.) {
                    return 2;
                }
                metrics[i].push_back(timings[i]);
                delta[i].push_back(timings[i] - timings[0]);
            }
            delta[0].back() = timings[2] - timings[1];
        }
        report(metrics[0], boost ? "0%" : "none");
        report(metrics[1], boost ? "50%" : "all");
        report(metrics[2], boost ? "100%" : "cone");
        report(delta[1], boost ? "50% minus 0%" : "all minus none");
        report(delta[2], boost ? "100% minus 0%" : "cone minus none");
        report(delta[0], boost ? "100% minus 50%" : "cone minus all");
        return 0;
    };
    if (boost) {
        std::puts("Shadow");
        if (summary(shadows)) {
            return 2;
        }
        std::puts("Colour");
    }
    return summary(results);
}
