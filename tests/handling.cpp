#include "flight.hpp"
#include "timeline.hpp"
#include <chrono>
#include <cstdio>
using namespace fly;

namespace {
constexpr int hz = Timeline::hz;
constexpr double dt = Timeline::step;

void go(Airframe &a, Pilot p, int ticks) {
    for (int i = 0; i < ticks; ++i) {
        integrate(a, p, {}, dt);
    }
}

double energy(const Airframe &a) {
    return gravity * a.location.z + .5 * norm2(a.velocity);
}

double bank(const Airframe &a) {
    WindAxes axes(Flow(a.pose.inverse() * (a.velocity - a.wind)));
    V3 up = a.pose.inverse() * zenith;
    return std::atan2(-dot(axes.side, up), dot(axes.normal, up));
}

bool power() {
    auto a = launch({}, 0);
    if (a.lever != a.power) {
        return false;
    }
    double previous = 0, rise = 0, phase = 0;
    for (int i = 0; i < 300 * hz; i++) {
        double oldRPM = a.rpm;
        integrate(a, {.boost = 1.}, {}, dt);
        if (i == hz / 2 && !(a.lever > .98 && a.lever > a.power + .15)) {
            return false;
        }
        if (a.power > .99 && !rise) {
            rise = (i + 1) * dt;
        }
        if (!(a.power >= previous && a.power <= 1 && a.rpm >= 1199.99 && a.rpm <= 1231 &&
              a.rotorPhase >= 0 && a.rotorPhase < 2 * pi)) {
            return false;
        }
        phase += .5 * (a.rpm + oldRPM) * dt / 60.;
        previous = a.power;
    }
    double turnError = std::abs(phase - std::floor(phase) - a.rotorPhase / (2 * pi));
    printf("Power · 99%% after %.2f s · 300 s %.3f m/s · %.0f prop turns · phase error %.3g\n",
           rise, a.speed, phase, turnError);
    if (!(rise > 3.5 && rise < 5. && std::abs(a.speed - Trim::surgeSpeed) < .06 &&
          std::abs(a.location.z) < 1. && turnError < 1.e-7)) {
        return false;
    }
    go(a, {.brake = 1}, 5 * hz);
    return a.power < .001 && a.speed < 155. && a.speed > 140.;
}

bool glide() {
    Pilot p{.cruise = false};
    auto a = launch({0, 0, 3500}, 0, 0, 0, Trim::cruiseSpeed, {}, p);
    for (int i = 0; i < 160 * hz; i++) {
        double before = energy(a);
        integrate(a, p, {}, dt);
        if (!(energy(a) < before && a.thrust == 0 && a.power == 0)) {
            return false;
        }
    }
    double cl = std::sqrt(Wyvern::parasitic / Wyvern::induced);
    double cosine = std::hypot(a.velocity.x, a.velocity.y) / a.speed;
    double optimum = std::sqrt(gravity * cosine / (pressureFactor(airDensity(a.location.z)) * cl));
    printf("Glide · 160 s %.2f m/s (local optimum %.2f) · sink %.2f m/s · lift/drag %.3f\n",
           a.speed, optimum, -a.velocity.z,
           wing(a.alpha, a.separation).lift / wing(a.alpha, a.separation).drag);
    return std::abs(a.speed - optimum) < 1. && a.velocity.z < -7.5 && a.velocity.z > -9.;
}

bool roll() {
    auto a = launch({0, 0, 700}, 0);
    go(a, {.roll = 1}, hz / 12);
    double response = deg(a.rates.y);
    go(a, {.roll = 1}, 3 * hz / 5 - hz / 12);
    go(a, {}, 20 * hz);
    double angle = deg(bank(a));
    printf("Turn entry · %.1f °/s after 83 ms · bank %.2f° after 600 ms tap · settled Δz %.3f m\n",
           response, angle, a.location.z - 700.);
    if (!(response > 45 && response < 70 && angle > 59 && angle < 62 &&
          std::abs(a.location.z - 700.) < 1. && std::abs(a.speed - 125.) < .01)) {
        return false;
    }
    go(a, {.level = true}, 10 * hz);
    if (!(std::abs(bank(a)) < .001 && std::abs(a.velocity.z) < .02)) {
        return false;
    }
    go(a, {.yaw = 1}, 2 * hz);
    double slip = deg(a.beta);
    go(a, {}, 2 * hz);
    return slip < -6.8 && slip > -7.2 && std::abs(a.beta) < .0001;
}

bool stall() {
    auto a = launch({0, 0, 1400}, 0, 0, 0, 69);
    go(a, {.pitch = 1.}, 5 * hz);
    double separation = a.separation;
    double alpha = deg(a.alpha);
    go(a, {.level = true}, 16 * hz);
    printf("Stall · incidence %.2f° separated %.1f%% · recovery %.2f m/s climb %.2f m/s\n", alpha,
           100 * separation, a.speed, a.velocity.z);
    return separation > .48 && a.separation < .0001 && a.speed > 85 && std::abs(a.velocity.z) < .25;
}

bool loop() {
    auto a = launch({0, 0, 700}, 0, 0, 0, 171.);
    double highest = 0, minUp = 1.;
    for (int i = 0; i < 24 * hz; i++) {
        integrate(a, {.pitch = 1., .boost = 1.}, {}, dt);
        highest = std::max(highest, a.location.z);
        minUp = std::min(minUp, a.pose.axes().up.z);
    }
    go(a, {.level = true}, 16 * hz);
    printf("Loop · %.0f m gain · min upward cosine %.4f · recovered climb %.3f m/s\n",
           highest - 700., minUp, a.velocity.z);
    return highest > 1450 && minUp < -.99 && std::abs(a.velocity.z) < .02 &&
           a.pose.axes().up.z > .99;
}

Airframe replay(int frames) {
    constexpr int64_t duration = 60'000'000'000;
    Timeline timeline;
    auto a = launch({475900, -478100, 1907}, rad(145.));
    auto tick = [&](int64_t n) {
        double t = n * dt;
        Pilot p{.pitch = .14 * std::sin(1.3 * t),
                .roll = .32 * std::cos(.72 * t),
                .yaw = .17 * std::sin(.56 * t),
                .boost = .5 + .48 * std::sin(.47 * t),
                .level = t > 48.};
        V3 wind{5 * std::sin(.2 * t), 3 * std::sin(t), .4 * std::sin(1.1 * t)};
        integrate(a, p, wind, dt);
    };
    for (int i = 0; i < frames; i++) {
        int64_t elapsed = (i + 1) * duration / frames - i * duration / frames;
        timeline.advance(elapsed, Timeline::Speed::normal, tick);
    }
    return a;
}

bool replay() {
    auto start = std::chrono::steady_clock::now();
    auto a = replay(60 * 37), b = replay(60 * 239);
    double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    double drift = length(a.location - b.location);
    printf("Repeat · 60 s gust replay at 37/239 Hz · Δx %.3g m · %.2f µs/tick including inputs\n",
           drift, seconds * 1.e6 / (hz * 120));
    return drift == 0 && norm2(a.velocity - b.velocity) == 0 && a.pose.w == b.pose.w &&
           norm2(a.pose.v - b.pose.v) == 0 && a.power == b.power && a.lever == b.lever &&
           a.rotorPhase == b.rotorPhase && a.speed > 75.;
}
} // namespace

int main() {
    if (!power()) {
        return 1;
    }
    if (!glide()) {
        return 2;
    }
    if (!roll()) {
        return 3;
    }
    if (!stall()) {
        return 4;
    }
    if (!loop()) {
        return 5;
    }
    if (!replay()) {
        return 6;
    }
}
