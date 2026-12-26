// Simulate the project's neutral wind routes at 240 Hz and inspect the live
// camera geometry at 60 Hz. No rendered images or timing-dependent inputs.
#include "../itinerary/trial.hpp"
#include "mount.hpp"
#include "optics.hpp"
#include "rhythm.hpp"
#include <cstdio>

namespace {
using namespace fly;
constexpr double aspect = 16. / 9.;
constexpr double px = 272, py = 486;

void sample(int id, const Terrain &field) {
    auto &route = itinerary::routes[id];
    itinerary::Flight flight(field, route);
    RigStabilizer s(flight.a.rates);
    const double vfov = actionFov(aspect);
    const double focal = 288. / std::tan(.5 * vfov);
    for (int tick = 0; tick < 60 * Timeline::hz; ++tick) {
        if (tick % 4 == 0) {
            AirView body;
            body.axes = flight.a.pose.axes();
            body.centre = flight.a.location;
            for (Mount m : {Mount::cockpit, Mount::fin, Mount::port, Mount::starboard}) {
                Camera rigid = mount(m).camera(body, vfov);
                Camera stabilized = s.apply(rigid, body.axes);
                V3 hardware = rigid.lens(aspect).ray(px / 512. - 1., py / 288. - 1.);
                V3 d = stabilized.lens(aspect).project(hardware);
                V3 a = rigid.axes.forward * focal, b = stabilized.axes.forward * focal;
                std::printf("%d,%d,%d,%.8f,%.8f,%.8f,%.8f,%.8f,%.8f,%.8f,%.8f,%.8f\n", id, int(m),
                            tick, deg(length(s.correction())), (1. + d.x) * 512. - px,
                            (1. + d.y) * 288. - py, a.x, a.y, a.z, b.x, b.y, b.z);
            }
        }
        flight.step();
        s.advance(flight.a.rates);
    }
}
} // namespace

int main(int argc, char **argv) {
    using namespace fly;
    if (argc < 2) {
        return 2;
    }
    std::printf("route,mount,tick,degrees,dx,dy,rigid_x,rigid_y,rigid_z,filtered_x,filtered_y,"
                "filtered_z\n");
    for (int i = 1; i < argc; ++i) {
        Region region = regionOf(argv[i]);
        Terrain field;
        const char *path[] = {argv[i]};
        field.load(path, 1, itinerary::atlasCentre(region));
        for (std::size_t k = 0; k < itinerary::routes.size(); ++k) {
            if (itinerary::routes[k].region == region) {
                sample(int(k), field);
            }
        }
    }
}
