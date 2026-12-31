// Use Journey::sample on both fixed camera fixtures and the first real route.
// This file can also be compiled against the earlier camera revisions.
#include "eyewear.hpp"
#include "journey.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace fly;
using Clock = std::chrono::steady_clock;
constexpr int hz = Timeline::hz;

void run(const Terrain &field, int trial, bool glasses) {
    Settings options;
    options.single = true;
    options.mount = 0;
    options.glasses = glasses;
    Journey j(field, options);
    bool route = trial >= 3, loaded = trial == 1;
    double tilt = trial == 2 ? rad(-25.) : 0.;
    if (trial != 4) {
        j.rig.verticalFov = eyewear::field(16. / 9.);
    }
    auto &a = j.aircraft;
    if (!route) {
        a = {};
        a.location.z = 425.;
        a.speed = loaded ? 152. : 125.;
        a.velocity = north * a.speed;
        a.rpm = loaded ? 1150. : 965.;
        a.power = loaded ? .95 : .75;
        a.load = loaded ? 3.5 : 1.;
        a.separation = loaded ? .14 : 0.;
        a.alpha = loaded ? rad(12.) : 0.;
        j.rig.tilt = tilt;
        j.head = HeadMotion(0., tilt);
        j.stabilization = RigStabilizer{};
    }

    std::vector<double> cost;
    for (int i = 1; i <= 32 * hz; ++i) {
        auto begin = Clock::now();
        if (route) {
            j.step({});
        } else {
            // Prescribe the local support acceleration for one tick.
            // Keep the rig level so the sky displacement is comparable.
            Airframe before = a;
            before.velocity -= zenith * ((a.load - 1.) * gravity * Timeline::step);
            a.location = a.location + a.velocity * Timeline::step;
            a.rotorPhase = std::fmod(a.rotorPhase + a.rpm * (pi / 30.) * Timeline::step, 2. * pi);
            j.head.advance(before, a, 0., tilt, true, Timeline::step, glasses);
            ++j.tick;
        }
        j.sample(0.);
        auto end = Clock::now();
        if (i <= 2 * hz) {
            continue;
        }
        cost.push_back(std::chrono::duration<double, std::nano>(end - begin).count());
        // A 60 cm fixture. Use a lower landmark for the instrument hold.
        constexpr double f = 1050.;
        const auto &c = j.scene.camera;
        auto base = eyewear::view(j.scene.aircraft, c.verticalFov, 0., tilt);
        V3 offset = {60. / f, 1., (trial == 2 ? -105. : 285.) / f};
        Point mark = base.eye + base.axes.world(offset) * .60;
        auto p = c.axes.local(mark - c.eye);
        std::printf("%d %d %.8f %.8f %.8f %.8f\n", trial, i, 640. + f * p.x / p.y,
                    360. - f * p.z / p.y, 360. + f * c.axes.forward.z / c.axes.up.z,
                    deg(std::atan2(c.axes.right.z, c.axes.up.z)));
    }
    if (j.resets != 1) {
        throw std::runtime_error("Unexpected impact on neutral route");
    }
    std::sort(cost.begin(), cost.end());
    std::fprintf(stderr, "%d tick + sample, p50 %.0f ns p95 %.0f ns\n", trial, cost[cost.size() / 2],
                 cost[cost.size() * 95 / 100]);
}

void check(const char *file) {
    auto t = Trace::load(file);
    t.verify();
    Playback forward(t), backward(t);
    std::vector<HeadMotion> heads;
    for (uint32_t i = 0; i < t.ticks(); ++i) {
        heads.push_back(forward.frame(2ull * i + 1, 2 * hz).head);
    }
    for (uint32_t i = t.ticks(); i--;) {
        const auto &a = heads[i];
        auto b = backward.frame(2ull * i + 1, 2 * hz).head;
        if (norm2(a.turn.value - b.turn.value) || norm2(a.turn.rate - b.turn.rate) ||
            norm2(a.shoulder.value - b.shoulder.value) || norm2(a.shoulder.rate - b.shoulder.rate) ||
            a.pan.value != b.pan.value || a.tilt.value != b.tilt.value ||
            a.pan.rate != b.pan.rate || a.tilt.rate != b.tilt.rate ||
            a.panAcceleration != b.panAcceleration || a.tiltAcceleration != b.tiltAcceleration ||
            a.twist.value != b.twist.value || a.twist.rate != b.twist.rate) {
            throw std::runtime_error("Head mismatch on reverse seek");
        }
    }
    std::fprintf(stderr, "%s verified %u reverse half-ticks\n", file, t.ticks());
}
} // namespace

int main(int argc, char **argv) {
    bool panel = argc == 3 && std::string_view(argv[1]) == "--panel";
    if (!panel && argc > 1 && std::string_view(argv[1]) != "clean") {
        for (int i = 1; i < argc; ++i) {
            check(argv[i]);
        }
        return 0;
    }
    fly::Terrain field;
    fly::Settings s;
    s.single = true;
    fly::loadWorld(field, s);
    if (panel) {
        s.mount = 0;
        s.glasses = true;
        fly::Journey flight(field, s);
        flight.look(0., fly::rad(-25.), 0.);
        for (int i = 0; i < 4 * hz; ++i) {
            flight.step({});
        }
        flight.beginRecording();
        for (int i = 0; i < 4 * hz; ++i) {
            flight.step({});
        }
        flight.save(argv[2]);
        flight.log->verify();
        return 0;
    }
    for (int i = 0; i < 5; ++i) {
        run(field, i, argc == 1);
    }
}
