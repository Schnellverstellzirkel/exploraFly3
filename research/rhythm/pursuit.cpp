// Input in integral mouse counts. Log both the physical lens and the
// voluntary turn to avoid attributing involuntary drift to steering.
#include "eyewear.hpp"
#include <cstdio>
#include <string_view>

namespace {
using namespace fly;

struct Sweep {
    int yaw, pitch, ticks;
    int ox{}, oy{};
};

void run(int id, Sweep input, bool pursuit) {
    Airframe a;
    a.load = 1.;
    AirView v;
    v.visible = v.cockpit = true;
    v.axes = orientation(0., 0.);
    v.load = 1.;
    v.clearance = 700.;
    HeadMotion h{rad(input.ox * .1), rad(input.oy * .1)};
    RigStabilizer stable;
    constexpr auto rate = Timeline::hz;
    for (int j = -rate / 2; j < int(input.ticks + rate * 2); ++j) {
        double f = std::clamp(double(j + 1) / std::max(1, input.ticks), 0., 1.);
        double x = (input.ox + std::round(input.yaw * f)) * .1,
               y = (input.oy + std::round(input.pitch * f)) * .1;
        double t = (j + 1) * Timeline::step;
        h.advance(a, a, rad(x), rad(y), true, Timeline::step, pursuit);
        auto c = eyewear::cockpit(v, rad(68.), h, stable, 11. + t, pursuit ? &a : nullptr);
        auto r = c.axes.right, d = c.axes.forward;
        auto p = c.eye - v.centre;
        std::printf("%d %.8f %.1f %.1f %.7f %.7f %.7f %.7f %.7f %.7f %.7f %.7f %.7f %.7f\n", id, t,
                    x, y, deg(h.pan.value), deg(h.tilt.value), deg(h.pan.rate), deg(h.tilt.rate),
                    deg(std::atan2(d.x, d.y)), deg(std::asin(d.z)),
                    deg(std::atan2(-r.z, c.axes.up.z)), p.x, p.y, p.z);
    }
}
} // namespace

int main(int argc, char **argv) {
    if (argc > 2 || (argc == 2 && std::string_view(argv[1]) != "direct")) {
        return 2;
    }
    // Impulses, steady hand panning, a fast check and a diagonal.
    constexpr Sweep moves[] = {{1, 0, 1},
                               {10, 0, 1},
                               {50, 0, 1},
                               {410, 0, 1},
                               {730, 0, 1},
                               {410, 0, 96},
                               {-720, 100, 96},
                               {850, -410, 120},
                               {440, -220, 120},
                               {40, 0, 60},
                               {155, 0, 60},
                               {500, 0, 60},
                               {0, 0, 120},
                               {850, -410, 120, -625, 50},
                               {440, -220, 120, -400, 50},
                               {360, -190, 120, -260, -15},
                               {410, 0, 96, -550, 60},
                               {-720, 100, 96, 110, -40},
                               {-410, 0, 120, 0, 0},
                               {0, -220, 120},
                               {-440, -220, 120, 400, 50}};
    for (int i = 0; i < int(std::size(moves)); ++i) {
        run(i, moves[i], argc == 1);
    }
}
