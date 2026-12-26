// An input recording, not a camera spline. Generate this file once and
// replay at any capture cadence, including while profiling the render passes.
#include "journey.hpp"
#include <cstdio>
#include <stdexcept>
#include <string_view>

namespace {
using namespace fly;

struct Glance {
    int start, ticks, right, up; // 240 Hz, mouse counts (+right, +up)
};

// Side check, nose, glance into the controls, bank reversal and a
// hold over the other wing. Press right click to centre between glances.
constexpr Glance looks[]{{178, 34, -725, -76}, {514, 28, 234, -61},    {768, 32, 31, -298},
                         {1188, 54, 820, 184}, {1570, 18, 168, 45},    {1677, 33, -635, -195},
                         {1930, 21, 369, 267}, {2496, 30, -520, -103}, {2656, 25, 343, -92},
                         {2760, 40, -531, 67}, {3130, 10, 39, -50}};
constexpr int centre[]{555, 965, 2150, 2900, 3200};

void mouse(Journey &j, int i) {
    for (auto at : centre) {
        if (i == at) {
            j.recenter();
        }
    }
    for (auto g : looks) {
        if (i < g.start || i >= g.start + g.ticks) {
            continue;
        }
        auto at = [&](int count, int t) {
            double u = double(t - g.start) / g.ticks;
            return int(std::round(count * (u * u * (3. - 2. * u))));
        };
        auto delta = [&](int count) { return at(count, i + 1) - at(count, i); };
        j.look(rad(.1 * delta(g.right)), rad(.1 * delta(g.up)), 0.);
    }
}

Pilot controls(double t) {
    Pilot p;
    auto pulse = [=](double a, double b) {
        return t > a && t < b ? std::sin(pi * (t - a) / (b - a)) : 0.;
    };
    p.roll = -.82 * pulse(.2, 1.3) + .80 * pulse(1.7, 2.9) + .9 * pulse(4.5, 5.75) -
             .84 * pulse(7.7, 9.25) - .48 * pulse(9.8, 10.8) + .57 * pulse(11.9, 13.1);
    p.pitch = .145 * pulse(1.2, 2.1) - .13 * pulse(3., 4.7) + .21 * pulse(5.2, 7.) -
              .16 * pulse(7.95, 9.85) + .15 * pulse(10.3, 12.);
    p.boost = .7 * pulse(4., 8.5);
    p.agile = true;
    return p;
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 2 || argc > 3) {
        throw std::invalid_argument("pilot FILE.eft [clean]");
    }
    Settings s;
    s.size = {1600, 900};
    s.mount = 0;
    s.single = true;
    s.glasses = argc == 2;
    if (argc > 2 && std::string_view(argv[2]) != "clean") {
        throw std::invalid_argument("Expected clean");
    }
    Terrain field;
    loadWorld(field, s);
    Journey j(field, s);
    j.beginRecording();
    std::puts("t  goal  head  tilt  roll  eye/mm (xyz)  bank load clearance");
    for (int i = 0; i < 14 * Timeline::hz; ++i) {
        mouse(j, i);
        j.step(controls(i * Timeline::step));
        if ((i + 1) % 24) {
            continue;
        }
        j.sample(0.);
        auto &a = j.scene.aircraft;
        V3 eye = a.axes.local(j.scene.camera.eye - a.centre) - wyvern::eye;
        auto &h = j.head;
        printf("%.1f %6.1f %6.1f %6.1f %6.1f  %5.0f %5.0f %5.0f  %6.1f %6.2f %.1f\n", j.scene.time,
               deg(j.rig.pan), deg(h.pan.value), deg(h.tilt.value), deg(h.turn.value.y),
               eye.x * 1000., eye.y * 1000., eye.z * 1000.,
               deg(std::atan2(-a.axes.right.z, a.axes.up.z)), a.load, a.clearance);
    }
    if (j.resets != 1) {
        throw std::runtime_error("Unexpected impact on the camera route");
    }
    j.save(argv[1]);
    j.log->verify();
    return 0;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
