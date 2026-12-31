// Export the unjittered camera at each 30 Hz replay sample in both rigid
// coordinate systems. Matching points never enter this calculation.
#include "journey.hpp"
#include <cstdio>
#include <stdexcept>

int main(int argc, char **argv) try {
    using namespace fly;
    if (argc != 2) {
        throw std::invalid_argument("readout-pose PILOT_GLANCES.eft");
    }
    Settings settings;
    settings.size = {1920, 1080};
    settings.single = true;
    settings.replay = argv[1];
    Terrain field;
    loadWorld(field, settings);
    Journey trip(field, settings);
    auto print = [](V3 v) { std::printf(" %.12g %.12g %.12g", v.x, v.y, v.z); };
    for (double start : {.78, 3.12, 5.1}) {
        for (int i = 0; i < 18; ++i) {
            int tick = std::lround(Timeline::hz * start) + i * (Timeline::hz / 30);
            trip.seek(tick);
            trip.sample(0.);
            const auto &cam = trip.scene.camera;
            const auto &body = trip.scene.aircraft;
            std::printf("%d %d %.12g", i, tick, 540. / std::tan(.5 * cam.verticalFov));
            print(cam.eye - Point{});
            print(cam.axes.right);
            print(-cam.axes.up);
            print(cam.axes.forward);
            print(body.axes.local(cam.eye - body.centre));
            print(body.axes.local(cam.axes.right));
            print(body.axes.local(-cam.axes.up));
            print(body.axes.local(cam.axes.forward));
            std::printf("\n");
        }
    }
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
