// Compare the native camera on controlled inputs, neutral flight and reference
// motion. Feed any measured pitch-rate sequence in radians/s at 240 Hz.
#include "../itinerary/trial.hpp"
#include "eyewear.hpp"
#include "rhythm.hpp"
#include <cstdio>
#include <string_view>

namespace {
using namespace fly;
constexpr double aspect = 16. / 9.;
constexpr int stride = Timeline::hz / 30;
static_assert(stride * 30 == Timeline::hz);

void pitch() {
    int tick;
    double rate;
    RigStabilizer s;
    while (std::scanf("%d %lf", &tick, &rate) == 2) {
        if (tick == 0) {
            s = RigStabilizer(east * rate);
        } else {
            s.advance(east * rate);
        }
        if (tick % stride == 0) {
            Camera c;
            auto a = s.apply(c, Axes{});
            auto b = s.pilot(c, Axes{}, Point{});
            std::printf("%.12g %.12g\n", std::asin(a.axes.forward.z), std::asin(b.axes.forward.z));
        }
    }
}

void sample(int id, int tick, const Airframe &a, const RigStabilizer &s, double pan = 0.,
            double tilt = 0.) {
    if (tick % stride != 0) {
        return;
    }
    const double vertical = eyewear::field(aspect);
    const double focal = 360. / std::tan(.5 * vertical);
    AirView view;
    view.centre = a.location;
    view.axes = a.pose.axes();
    const auto pivot = view.centre + view.axes.world(wyvern::eye + eyewear::pivot);
    const auto nominal = eyewear::view(view, vertical);
    const auto rigid = eyewear::view(view, vertical, pan, tilt);
    const auto action = s.apply(rigid, view.axes);
    const auto pilot = s.pilot(rigid, view.axes, pivot);
    // Nominal hardware landmark at 60 cm axial distance. The placement
    // controls parallax and is independent of the actual aircraft mesh.
    const auto landmark = nominal.eye + nominal.axes.world({60. / focal, 1., 285. / focal}) * .60;
    std::printf("%d,%d,%.8f,%.8f,%.8f,%.8f", id, tick, deg(length(a.rates)),
                deg(length(s.headTurn())), length(pilot.eye - rigid.eye) * 1000.,
                length(pilot.eye - nominal.eye) * 1000.);
    for (const auto &camera : {rigid, action, pilot}) {
        const auto &r = camera.axes;
        const double horizon = 360. + focal * r.forward.z / r.up.z;
        const auto p = r.local(landmark - camera.eye);
        std::printf(",%.8f,%.8f,%.8f,%.8f", 640. + focal * p.x / p.y, 360. - focal * p.z / p.y,
                    horizon, deg(std::atan2(r.right.z, r.up.z)));
    }
    std::printf("\n");
}

void neutral(int id, const Terrain &field) {
    itinerary::Flight flight(field, itinerary::routes[id]);
    RigStabilizer s(flight.a.rates);
    for (int tick = 0; tick < 60 * Timeline::hz; ++tick) {
        sample(id, tick, flight.a, s);
        flight.step();
        s.advance(flight.a.rates);
    }
}

void controls() {
    constexpr double h = Timeline::step;
    auto a = launch({1500., -4000., 3000.}, rad(30.));
    RigStabilizer s(a.rates);
    for (int tick = 0; tick < 40 * Timeline::hz; ++tick) {
        const double t = tick * h;
        Pilot input;
        double pan = 0., tilt = 0.;
        if (t >= 1. && t < 14.) {
            const double u = t - 1.;
            input.pitch = .035 * std::sin(2 * pi * u * (.21 + .075 * u));
            input.roll = .055 * std::sin(2 * pi * u * .31);
            input.yaw = .035 * std::sin(2 * pi * u * .45);
        } else if (t >= 16. && t < 24.) {
            pan = rad(26.) * std::sin(.5 * pi * t);
            tilt = rad(8.) * std::sin(pi * t);
        } else if (t >= 26. && t < 36.) {
            input.pitch = .22 * std::sin(2 * pi * (t - 26.) * .5);
            input.roll = .48 * std::sin(2 * pi * (t - 26.) * .4);
            input.yaw = .1 * std::sin(2 * pi * (t - 26.) * .6);
        }
        sample(-1, tick, a, s, pan, tilt);
        integrate(a, input, {}, h);
        s.advance(a.rates);
    }
}
} // namespace

int main(int argc, char **argv) {
    using namespace fly;
    if (argc == 2 && std::string_view(argv[1]) == "--pitch") {
        pitch();
        return 0;
    }
    std::printf("route,tick,rate,head,shift_mm,total_mm,rx,ry,rh,rr,ax,ay,ah,ar,px,py,ph,pr\n");
    controls();
    for (int i = 1; i < argc; ++i) {
        Region region = regionOf(argv[i]);
        Terrain field;
        const char *path[] = {argv[i]};
        field.load(path, 1, itinerary::atlasCentre(region));
        for (std::size_t k = 0; k < itinerary::routes.size(); ++k) {
            if (itinerary::routes[k].region == region) {
                neutral(int(k), field);
            }
        }
    }
}
