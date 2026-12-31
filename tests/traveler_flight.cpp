#include "approach_track.hpp"
#include "timeline.hpp"
#include "traveler_flight.hpp"
#include "wing.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>

using namespace fly;
using traveler::Flight;

namespace {
constexpr int hz = Timeline::hz;
constexpr double dt = Timeline::step, mph = .44704, ft = .3048, gross = 2200. * .45359237;

void check(bool valid, const char *what) {
    if (!valid) {
        std::fprintf(stderr, "Traveler flight check failed at %s\n", what);
        std::exit(1);
    }
}

double bank(Axes a) { return deg(std::atan2(-a.right.z, a.up.z)); }

double rpm(const Flight &f) { return f.radiansPerSecond * 30. / pi; }

void takeover(const ApproachTrack &track) {
    double drift{}, pitch{}, vertical{}, displacement{}, angle{}, phase{};
    int keys = 0;
    auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < int(ApproachTrack::length * hz); ++i) {
        auto view = track.sample(i * dt);
        auto body = view.body();
        Flight f;
        f.takeover(view, 479.52);
        auto axes = f.body().axes;
        check(length(f.centre - body.centre) < 1e-12 && length(axes.up - body.axes.up) < 1e-12 &&
                  length(axes.forward - body.axes.forward) < 1e-12 &&
                  length(f.velocity - view.velocity) == 0. && length(f.rates - view.rates) == 0. &&
                  f.phase == view.phase && f.radiansPerSecond == view.radiansPerSecond &&
                  f.aim.z == view.aim.z && f.aim.w == view.aim.w,
              "handoff state");
        auto q = f.orientation;
        f.step({});
        V3 dx = f.centre - body.centre;
        V3 rotation = (q.inverse() * f.orientation).vector();
        displacement = std::max(displacement, length(dx - view.velocity * dt));
        angle = std::max(angle, length(rotation - view.rates * dt));
        phase = std::max(phase, std::abs(f.phase - view.phase - view.radiansPerSecond * dt));
        if (i % (hz / ApproachTrack::hz) != 0) {
            continue;
        }
        ++keys;
        for (int j = 1; j < 3 * hz; ++j) {
            f.step({});
        }
        auto end = f.body().axes;
        check(std::isfinite(f.centre.z + end.up.z + f.power), "neutral propagation");
        drift = std::max(drift, std::abs(bank(end) - bank(axes)));
        double delta = std::asin(end.forward.z) - std::asin(axes.forward.z);
        pitch = std::max(pitch, std::abs(deg(delta)));
        vertical = std::max(vertical, std::abs(f.velocity.z - view.velocity.z));
    }
    double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start)
                    .count();
    std::printf("First tick vs tangent %.2f um, %.2f urad, shaft %.2f urad. "
                "%d neutral starts x 3 s, max bank %.2f deg, pitch %.2f deg, "
                "vertical speed change %.2f m/s. %.0f ns/tick including checks\n",
                displacement * 1e6, angle * 1e6, phase * 1e6, keys, drift, pitch, vertical,
                ns / (keys * (3 * hz - 1) + int(ApproachTrack::length * hz)));
    check(displacement < 5e-5 && angle < 1e-4 && phase < 2e-4, "first derivative");
    check(drift < 3. && pitch < 6. && vertical < 1.6, "neutral departure");
}

Flight run(Flight f, Pilot p, int ticks) {
    for (int i = 0; i < ticks; ++i) {
        f.step(p);
    }
    return f;
}

void controls() {
    Flight f;
    for (double altitude : {0., 500., 2500.}) {
        f.reset({0., 0., altitude}, 1.3, 0.);
        auto next = run(f, {}, 60 * hz);
        check(length((next.centre - f.centre) - f.velocity * 60.) < 1e-6 &&
                  length(next.rates) < 1e-8 && std::abs(next.load - next.body().axes.up.z) < 1e-8,
              "level reset trim");
    }
    f.reset({}, 0., 500.);
    for (double sign : {-1., 1.}) {
        auto roll = run(f, {.roll = sign}, hz);
        auto pitch = run(f, {.pitch = sign}, hz / 2);
        auto yaw = run(f, {.yaw = sign}, hz / 2);
        check(sign * bank(roll.body().axes) > 40. && sign * roll.rates.y > .7, "aileron");
        check(sign * pitch.velocity.z > 3. && sign * pitch.rates.x > .25, "elevator");
        check(sign * yaw.rates.z < -.25 && sign * yaw.body().axes.forward.x > .08, "rudder");
    }
    auto fast = run(f, {.boost = 1.}, 3 * hz);
    auto slow = run(f, {.brake = 1.}, 3 * hz);
    check(fast.aim.z == 1.f && slow.aim.z == 0.f && rpm(fast) - rpm(slow) > 800., "shaft");
    check(run(fast, {}, hz).aim.z == 1.f && run(slow, {}, hz).aim.z == 0.f, "retained lever");
    f.trim = .2;
    check(run(f, {}, hz).velocity.z > 1., "nose-up trim");
    f.flapTarget = 1.;
    auto flaps = run(f, {}, 2 * hz);
    check(std::abs(flaps.aim.w - .4) < 1e-6 && run(flaps, {}, 4 * hz).aim.w == 1.f, "flap drive");
}

// Hold pose and velocity between ticks like a tunnel balance. Let the
// engine and the surfaces evolve. Climb is a specific excess power estimate.
void hold(Flight &f, double speed, double alpha, Pilot p) {
    f.centre = {};
    f.orientation = attitude(0., alpha);
    f.velocity = north * speed;
    f.rates = {};
    f.step(p);
}

double excess(double height, double speed) {
    Flight f;
    f.reset({}, 0., height, speed, gross);
    double alpha = std::asin(f.body().axes.forward.z);
    for (int i = 0; i < 10 * hz; ++i) {
        hold(f, speed, alpha, {.boost = 1.});
    }
    return f.acceleration.y * speed / gravity * (60. / ft);
}

void performance() {
    Flight f;
    f.reset({}, 0., 0.);
    for (int i = 0; i < 12 * hz; ++i) {
        hold(f, 0., 0., {.boost = 1.});
    }
    std::printf("Static %.0f rpm. Peak vertical force / weight", rpm(f));
    check(rpm(f) > 2250. && rpm(f) < 2375., "static rpm");
    for (double flap : {0., 1.}) {
        f.reset({}, 0., 0., 50., gross);
        double speed = (flap ? 58. : 62.) * mph;
        f.flapTarget = flap;
        double peak{};
        for (int j = -8 * hz; j < 12 * hz; ++j) {
            hold(f, speed, rad(std::max(0., 2. * j * dt)), {.brake = 1.});
            peak = std::max(peak, 1. + f.acceleration.z / gravity);
        }
        std::printf(" %.4f at %.0f mph", peak, speed / mph);
        check(std::abs(peak - 1.) < .01 && f.separation > .95, "stall and lift loss");
    }
    std::printf(". Climb fpm");
    for (auto row : {V3{0., 91., 660.}, V3{2500., 89., 550.}, V3{4500., 88., 460.},
                     V3{6500., 87., 370.}, V3{8500., 86., 280.}, V3{10500., 85., 200.}}) {
        double height = ft * row.x;
        double speed = (row.y + 1.) * mph * std::sqrt(1.225 / airDensity(height));
        double climb = excess(height, speed);
        std::printf(" %.1f", climb);
        check(std::abs(climb - row.z) < 10., "specific excess power");
    }
    std::printf("\n");
    check(excess(0., 153. * mph) > 0. && excess(0., 160. * mph) < 0., "sea-level maximum");
    check(excess(8500. * ft, 146. * mph) > 0. && excess(8500. * ft, 148. * mph) < 0.,
          "high cruise");
    struct Cruise {
        double altitude, tas, shaft, power;
    };
    for (auto row : {Cruise{2500., 142., 2600., .76}, Cruise{4500., 127., 2400., .61},
                     Cruise{6500., 148., 2700., .78}, Cruise{8500., 147., 2700., .75},
                     Cruise{10500., 110., 2300., .51}}) {
        f.reset({}, 0., ft * row.altitude, mph * row.tas, gross);
        check(std::abs(rpm(f) - row.shaft) < 40. && std::abs(f.power - row.power) < .02,
              "cruise table");
    }
}

void departures(const ApproachTrack &track) {
    double stall{}, roll{};
    for (int j = 0; j < 36; ++j) {
        Flight f;
        f.takeover(track.sample(j * .85), 479.52);
        if (j % 4 == 0) {
            f.orientation = attitude(j, rad(92.), rad(160.));
            f.velocity = j ? V3{13., -30., -12.} : V3{};
        }
        for (int i = 0; i < 30 * hz; ++i) {
            int k = j + i / (2 * hz);
            Pilot p{double(k % 3 - 1), double(k / 3 % 3 - 1), double(k / 9 % 3 - 1)};
            p.boost = k % 2;
            p.brake = 1. - p.boost;
            f.step(p);
            auto a = f.body().axes;
            check(length(f.velocity) < 200. && length(f.rates) < 16. &&
                      std::isfinite(f.phase + f.load + f.power + f.induced) &&
                      length(cross(a.right, a.forward) - a.up) < 1e-12,
                  "departure through low or reversed flow");
            stall = std::max(stall, f.separation);
            roll = std::max(roll, std::abs(f.rates.y));
        }
    }
    check(stall > .99 && roll > 1., "full separation and rotation");
}
} // namespace

int main() {
    ApproachTrack track;
    takeover(track);
    controls();
    performance();
    departures(track);
}
