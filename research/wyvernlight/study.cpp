#include "aircraftlight_cache.hpp"
#include "journey.hpp"
#include <cstdio>
#include <filesystem>
#include <stdexcept>

using namespace fly;

namespace {
// Read the same four transfer vectors used by chartRimLight. Rerun after
// changing the cockpit geometry or the angular sampling of the bake.
void transfer() {
    auto mesh = wyvern::build();
    if (!wyvern::lighting::read(mesh, "assets/aircraftlight.efa")) {
        throw std::runtime_error("Need a matching aircraftlight bake");
    }
    std::array<bool, 4> found{};
    for (unsigned i = 0; i < 6; ++i) {
        auto &v = mesh.vertices.at(mesh.indices.at(mesh.chartBegin + i));
        unsigned corner = unsigned(v.param.x > .5f) + 2 * unsigned(v.param.y > .5f);
        if (!found[corner]) {
            auto q = std::bit_cast<std::array<unsigned char, 4>>(v.normal.w);
            std::printf("corner %u  M %.3f %.3f %.3f  V %.3f\n", corner, (q[1] - 128) / 508.,
                        (q[2] - 128) / 508., (q[3] - 64) / 248., q[0] / 255.);
            found[corner] = true;
        }
    }
    for (bool valid : found) {
        if (!valid) {
            throw std::runtime_error("Display topology changed");
        }
    }
}

void record(const std::filesystem::path &directory, unsigned route, const char *name) {
    Settings settings;
    settings.route = route - 1;
    settings.size = {1920, 1080};
    settings.single = true;
    bool pull = route == 8;
    settings.mount = pull ? 1 : 0;
    Terrain field;
    loadWorld(field, settings);
    Journey trip(field, settings);
    for (int i = 0; i < 2 * Timeline::hz; ++i) {
        trip.step({});
    }
    trip.beginRecording();
    for (int i = 0; i < 8 * Timeline::hz; ++i) {
        double t = i * Timeline::step;
        Pilot input;
        if (pull) {
            input.pitch = t >= .4 && t < 3.6 ? .85 : 0.;
            input.surge = t > 3.9;
            input.boost = input.surge ? 1. : 0.;
        } else {
            if (route == 1) {
                input.roll = t < 1.6 ? .12 : t > 5.6 && t < 7.2 ? -.12 : 0.;
            }
            trip.inspectChart(t >= 2 && t < 5.4, Timeline::step);
        }
        trip.step(input);
        if (i % (Timeline::hz / 4) == 0) {
            trip.sample(0.);
            if (i == (pull ? 1 : 4) * Timeline::hz) {
                auto &a = trip.shown;
                auto sun = a.pose.inverse() * trip.scene.light.sun;
                double incidence = dot(V3{.3512, -.8273, .4384}, sun);
                std::printf("route %u, t %.2f s, load %.2f g, chart n.L %.2f\n", route, t,
                            a.load, incidence);
            }
        }
    }
    trip.save((directory / name).c_str());
    trip.log->verify();
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 2) {
        throw std::invalid_argument("wyvern-study OUTPUT_DIRECTORY");
    }
    transfer();
    std::filesystem::create_directories(argv[1]);
    record(argv[1], 1, "close.eft");
    record(argv[1], 3, "chart3.eft");
    record(argv[1], 7, "chart7.eft");
    record(argv[1], 8, "pull.eft");
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
