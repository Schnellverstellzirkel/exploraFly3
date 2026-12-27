#include "journey.hpp"
#include <cstdio>
#include <stdexcept>
using namespace fly;

// Record the same input path as the held N key. No replacement camera,
// override of the flight model or offline-only display state.
int main(int argc, char **argv) try {
    if (argc != 2) {
        throw std::invalid_argument("chart-flight OUTPUT.eft");
    }
    Settings settings;
    settings.size = {1920, 1080};
    settings.mount = 0;
    settings.single = true;
    Terrain field;
    loadWorld(field, settings);
    Journey trip(field, settings);
    for (int i = 0; i < 2 * Timeline::hz; ++i) {
        trip.step({});
    }
    auto before = trip.rig;
    trip.beginRecording();
    for (int i = 0; i < 8 * Timeline::hz; ++i) {
        double seconds = i * Timeline::step;
        Pilot input;
        input.roll = seconds < 1.6 ? .12 : seconds > 5.6 && seconds < 7.2 ? -.12 : 0.;
        trip.inspectChart(seconds >= 2 && seconds < 5.4, Timeline::step);
        trip.step(input);
        if (i % Timeline::hz == 0) {
            trip.sample(0.);
            const auto &c = trip.scene.camera;
            auto p =
                c.axes.local(trip.shown.location + trip.shown.pose * wyvern::chartCentre - c.eye);
            double sy = 1. / std::tan(.5 * c.verticalFov) / p.y;
            std::printf("t %.1f  fov %.1f  map NDC %.3f %.3f\n", seconds, deg(c.verticalFov),
                        p.x * sy / trip.aspect, p.z * sy);
            if (seconds >= 3 && seconds <= 5 &&
                (p.y <= 0. || std::abs(p.x * sy / trip.aspect) > .3 || std::abs(p.z * sy) > .3)) {
                throw std::runtime_error("Missed the display");
            }
        }
    }
    if (before.pan != trip.rig.pan || before.tilt != trip.rig.tilt ||
        std::abs(before.verticalFov - trip.rig.verticalFov) > 1.e-10) {
        throw std::runtime_error("Glance changed the saved view");
    }
    trip.save(argv[1]);
    trip.log->verify();
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
