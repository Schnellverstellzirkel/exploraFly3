#include "flight.hpp"
#include "handling.hpp"
#include "wind.hpp"
#include <cstdio>
#include <cstdlib>

namespace {
using namespace fly;
constexpr double dt = Timeline::step;
constexpr int hz = Timeline::hz;

void check(bool ok, const char *why) {
    if (!ok) {
        std::fprintf(stderr, "Keyboard handling failed · %s\n", why);
        std::exit(1);
    }
}

V3 axes(Pilot p) {
    return {p.pitch, p.roll, p.yaw};
}

double bank(const Airframe &a) {
    WindAxes axes(Flow(a.pose.inverse() * (a.velocity - a.wind)));
    V3 up = a.pose.inverse() * zenith;
    return std::atan2(-dot(axes.side, up), dot(axes.normal, up));
}

void pressure() {
    Handling h;
    Pilot other{.pitch = .23,
                .roll = -.95,
                .yaw = .07,
                .boost = .63,
                .brake = .3,
                .cruise = false,
                .level = true};
    for (bool assist : {true, false}) {
        auto analog = h.update({}, other, assist);
        check(norm2(axes(analog) - axes(other)) == 0., "analog passthrough");
        V3 key{1., -1., 1.};
        auto start = h.update(key, other, assist);
        check(start.boost == other.boost && start.brake == other.brake &&
                  start.cruise == other.cruise && start.level == other.level,
              "power and flags");
        V3 previous = axes(start);
        for (int i = 1; i <= hz; ++i) {
            V3 v = axes(h.update(key, other, assist));
            check(v.x >= previous.x && v.y <= previous.y && v.z >= previous.z && v.x <= 1. &&
                      v.y >= -1. && v.z <= 1.,
                  "monotone bounded hold");
            previous = v;
        }
        check(norm2(previous - key) == 0., "full authority");
        h.reset();
        check(norm2(axes(h.update(key, other, assist)) - axes(start)) == 0., "reset");
        check(norm2(axes(h.update({}, other, assist)) - axes(other)) == 0., "analog takeover");
        check(norm2(axes(h.update(-key, other, assist)) + axes(start)) == 0., "odd symmetry");
        if (!assist) {
            check(norm2(axes(start) - key) == 0., "raw keys");
            auto direct = axes(h.update(key * .25, other, false));
            check(length(direct - (key * .25 + axes(other) * .75)) < 1e-14, "raw partial tick");
        }
    }
    // Neither switching to direct control nor a gamepad takeover may
    // leave the tail of a previous keyboard command in the delay line.
    for (bool direct : {true, false}) {
        h.reset();
        for (int i = 0; i < hz; ++i) {
            h.update({0, 1, 0}, {});
        }
        double takeover = direct ? 0. : -.25;
        check(h.update({}, {.roll = takeover}, !direct).roll == takeover, "handoff");
        for (int i = 0; i < hz; ++i) {
            check(h.update({}, {}).roll == 0., "stale roll demand");
        }
    }
}

void partition() {
    auto pulse = [](double ticks, double shift) {
        Handling h;
        V3 sum{};
        for (int i = 0; i < 2 * hz; ++i) {
            double duty =
                std::max(0., std::min(i + 1., ticks + shift) - std::max(double(i), shift));
            sum += axes(h.update({duty, -duty, duty}, {}));
        }
        return sum;
    };
    double worst = 0.;
    for (double lengthTicks : {.1, 1., 3.7, 23., 70.8, 96.2, 107.95, 120., 190.2}) {
        V3 whole = pulse(lengthTicks, 0.);
        for (int i = 1; i < 100; ++i) {
            worst = std::max(worst, length(pulse(lengthTicks, i * .01) - whole) * dt);
        }
    }
    std::printf("Key timing · peak impulse error %.3g s under fractional shifts\n", worst);
    check(worst < 2.e-14, "subtick placement");
}

struct Response {
    double tap{}, acceleration{}, lateral{}, onset{}, reversal{}, residual{};
};

Response response(bool assisted) {
    constexpr int turn = 192;
    Handling key, tap;
    auto a = launch({0, 0, 700}, 0), b = a;
    Response r;
    for (int i = 0; i < 3 * hz; ++i) {
        double input = i < turn ? 1. : i < 2 * turn ? -1. : 0.;
        V3 before = a.rates;
        integrate(a, key.update({0, input, 0}, {}, assisted), {}, dt);
        integrate(b, tap.update({0, i < 20 ? 1. : 0., 0}, {}, assisted), {}, dt);
        V3 alpha = (a.rates - before) / dt;
        V3 omega = (a.rates + before) * .5;
        // Rotational contribution to lateral acceleration at cockpit eye.
        V3 acc = cross(alpha, wyvern::eye) + cross(omega, cross(omega, wyvern::eye));
        r.acceleration = std::max(r.acceleration, deg(length(alpha)));
        r.lateral = std::max(r.lateral, std::abs(acc.x) / gravity);
        if (!r.onset && a.rates.y > rad(3.)) {
            r.onset = (i + 1) * dt;
        }
        if (!r.reversal && i >= turn && a.rates.y < 0.) {
            r.reversal = (i + 1 - turn) * dt;
        }
    }
    r.tap = deg(bank(b));
    r.residual = deg(bank(a));
    return r;
}

void reversals() {
    auto raw = response(false), smooth = response(true);
    std::printf("Roll · 83 ms tap %.2f° → %.2f° · reversal peak %.0f → %.0f°/s² · "
                "eye %.2f → %.2f g · onset %.1f ms · reverse %.1f ms\n",
                raw.tap, smooth.tap, raw.acceleration, smooth.acceleration, raw.lateral,
                smooth.lateral, smooth.onset * 1.e3, smooth.reversal * 1.e3);
    check(smooth.tap > 1. && smooth.tap < 2. && raw.tap > 8., "short press precision");
    check(smooth.acceleration < raw.acceleration * .5 && smooth.lateral < raw.lateral * .5,
          "roll transient");
    check(smooth.onset > 0. && smooth.onset < .065 && smooth.reversal > 0. &&
              smooth.reversal < .2 && std::abs(smooth.residual) < .2,
          "response time and reversal");
}

void circling() {
    // At nominal cruise compare achieved heading rate and slip with a
    // coordinated turn at the measured bank after releasing the roll key.
    for (double sign : {-1., 1.}) {
        Handling h;
        auto a = launch({0, 0, 700}, 0);
        double slip = 0.;
        for (int i = 0; i < 10 * hz; ++i) {
            integrate(a, h.update({0, i < 144 ? sign : 0., 0}, {}), {}, dt);
            slip = std::max(slip, std::abs(a.beta));
        }
        const double phi = bank(a);
        const double rate = -(a.pose * a.rates).z;
        const double expected = gravity * std::tan(phi) / a.speed;
        std::printf("Keyboard turn · %.2f° bank · peak slip %.4f° · heading error %.5g°/s · height "
                    "%+.2f m\n",
                    deg(phi), deg(slip), deg(rate - expected), a.location.z - 700.);
        check(sign * deg(phi) > 35 && sign * deg(phi) < 50 && slip < rad(.2) &&
                  std::abs(rate - expected) < rad(.01) && std::abs(a.location.z - 700.) < 1.,
              "coordinated bank capture");
    }
}

void pitchInRoll() {
    // Bank compensation needs to yield to the pilot at the pitch stops.
    // Check the whole transition from steep turn to inverted flight.
    for (bool assist : {false, true}) {
        double weakestRate = 1.e6, weakestLoad = 1.e6;
        for (double speed : {125., 155., 171.}) {
            for (double sign : {-1., 1.}) {
                for (double direction : {-1., 1.}) {
                    Handling h;
                    auto a = launch({0, 0, 700}, 0, 0, 0, speed);
                    double angle = 0.;
                    for (int i = 0; i < 3 * hz && angle < 155.; ++i) {
                        integrate(a, h.update({sign, direction, 0}, {}, assist), {}, dt);
                        angle = direction * deg(bank(a));
                        if (angle >= 65.) {
                            weakestRate = std::min(weakestRate, sign * deg(a.rates.x));
                            weakestLoad = std::min(weakestLoad, sign * a.load);
                        }
                    }
                    check(angle >= 155., "bank crossing");
                }
            }
        }
        std::printf("Pitch in roll · %s · minimum commanded-direction response %.2f°/s, %.2f g\n",
                    assist ? "assisted" : "raw", weakestRate, weakestLoad);
        check(weakestRate > 0. && weakestLoad > 2., "pitch sense through knife-edge");
    }
}

void recovery() {
    double roll = 0., pitch = 0., peak = 0., slowest = 0.;
    for (double speed : {65., 125., 171.}) {
        for (double angle : {-175., -60., 60., 175.}) {
            double slope = angle > 0. ? -20. : 20.;
            auto a = launch({0, 0, 700}, 0, rad(slope), rad(angle), speed);
            Flow f(a.pose.inverse() * a.velocity);
            Pilot p{.pitch = 1., .roll = -1., .level = true};
            auto command = recoveryInput(p, f, WindAxes(f), a.pose.inverse() * zenith, a.separation,
                                         a.rates, airDensity(a.location.z));
            check(command.pitch == p.pitch && command.roll == p.roll, "manual override");
            for (int i = 0; i < 20 * hz; ++i) {
                V3 before = a.rates;
                integrate(a, {.level = true}, {}, dt);
                V3 alpha = (a.rates - before) / dt;
                roll = std::max(roll, std::abs(deg(alpha.y)));
                pitch = std::max(pitch, std::abs(deg(alpha.x)));
                peak = std::max(peak, std::abs(deg(a.rates.y)));
                if (std::abs(bank(a)) > rad(1.)) {
                    slowest = std::max(slowest, (i + 1) * dt);
                }
            }
            check(std::abs(bank(a)) < rad(.1) && std::abs(a.velocity.z) < .2, "level capture");
        }
    }
    std::printf("Level · 12 entries · roll/pitch peaks %.0f/%.0f°/s² · rate %.1f°/s · "
                "within 1° by %.2f s\n",
                roll, pitch, peak, slowest + dt);
    check(roll < 1000 && pitch < 800 && peak < 110 && slowest < 4., "level transients");
}

void glideFromPower() {
    // Cutting the boost lever must eventually reach the exact idle state
    // used by glide trim, while the turbine still winds down over time.
    auto a = launch({0, 0, 3500}, 0, 0, 0, Trim::cruiseSpeed, {}, {.boost = 1.});
    Handling h;
    double idle = 0., remaining = 0.;
    for (int i = 0; i < 160 * hz; ++i) {
        integrate(a, h.update({}, {.cruise = false}), {}, dt);
        if (!idle && a.actuators.boost == 0.) {
            idle = (i + 1) * dt;
            remaining = a.power;
        }
    }
    std::printf("Glide from boost · idle %.3f s · power then %.1f%% · after 160 s "
                "%.2f m/s, sink %.2f m/s\n",
                idle, 100. * remaining, a.speed, -a.velocity.z);
    check(idle > 0. && idle < 1. && remaining > .1 && a.speed > 94. && a.speed < 97. &&
              a.velocity.z < -7.5 && a.velocity.z > -9.,
          "glide after power");
}

Airframe flyGusts(const Terrain &field, int fps) {
    Timeline clock;
    Handling h;
    Wind wind;
    const Point start{5009., 5600., 990.};
    auto a = launch(start, rad(185), 0, 0, Trim::cruiseSpeed, wind.sample(field, start, 0.));
    double minClearance = 1e6, slip = 0., drift = 0., peakSpeedError = 0.;
    auto tick = [&](int64_t n) {
        double roll = (n >= hz && n < hz + 108) ? 1. : (n >= 6 * hz && n < 6 * hz + 108) ? -1. : 0.;
        auto p = h.update({0, roll, 0}, {.level = n >= 11 * hz});
        integrate(a, p, wind.sample(field, a.location, n * dt), dt);
        minClearance = std::min(minClearance, a.location.z - field.ground(a.location));
        slip = std::max(slip, std::abs(a.beta));
        drift = std::max(drift, std::abs(a.location.z - start.z));
        peakSpeedError = std::max(peakSpeedError, std::abs(a.speed - Trim::cruiseSpeed));
    };
    constexpr int64_t second = 1'000'000'000;
    for (int i = 0; i < 16 * fps; ++i) {
        clock.advance((i + 1) * second / fps - i * second / fps, Timeline::Speed::normal, tick);
    }
    std::printf("Olden gusts · %d Hz · clearance %.1f m · Δz %.2f m · Δv %.2f m/s · slip %.3f° · "
                "final bank %.3f°\n",
                fps, minClearance, drift, peakSpeedError, deg(slip), deg(bank(a)));
    check(clock.tick == 16 * hz && minClearance > 100 && drift < 30 && peakSpeedError < 6 &&
              slip < rad(1.) && std::abs(bank(a)) < rad(.5),
          "gust handling");
    return a;
}
} // namespace

int main() {
    pressure();
    partition();
    reversals();
    circling();
    pitchInRoll();
    recovery();
    glideFromPower();
    fly::Terrain t;
    const char *paths[]{"assets/olden.efh"};
    t.load(paths, 1);
    auto a = flyGusts(t, 37), b = flyGusts(t, 239);
    check(norm2(a.location - b.location) == 0 && norm2(a.velocity - b.velocity) == 0 &&
              a.pose.w == b.pose.w && norm2(a.pose.v - b.pose.v) == 0 && a.power == b.power &&
              a.rotorPhase == b.rotorPhase,
          "fixed-tick gust replay");
}
