#include "traveler_run.hpp"
#include "traveler_site.hpp"
#include "traveler_sound.hpp"
#include <cstdio>
#include <cstdlib>

using namespace fly;
using traveler::Airfield;
using traveler::Run;
namespace {
void require(bool ok, const char *message) {
    if (!ok) {
        std::fprintf(stderr, "Traveler handoff: %s\n", message);
        std::abort();
    }
}

void sampleCuts(const ApproachTrack &track, const test::Site &world, Airfield site) {
    // At a cut there is no clock reset, pose blend, shaft snap or throttle
    // change, including the seven held subframes after the final exposure.
    for (int tick = 0; tick < ApproachTrack::length * Timeline::hz; tick += 7) {
        double t = double(tick) / Timeline::hz;
        auto measured = track.sample(t, -.25);
        Run run;
        run.take(track, t, site);
        auto state = run.preview(site);
        auto view = state.seat.view(state.flight, -.25);
        require(run.time() == t && length(view.camera.eye - measured.camera.eye) < 1e-8,
                "time/eye at cut");
        require(length(view.camera.axes.forward - measured.camera.axes.forward) < 1e-8 &&
                    length(view.camera.axes.right - measured.camera.axes.right) < 1e-8,
                "pose at cut");
        require(view.compensation == measured.compensation && view.phase == measured.phase &&
                    view.aim.z == measured.aim.z && std::abs(view.sweepX - measured.sweepX) < 1e-8,
                "capture at cut");
        auto s = traveler::listen(view, world, 27, true);
        auto before = s;
        traveler::applyLoads(s, state, false);
        require(s.glasses && s.segment == 27 && s.phase == before.phase &&
                    std::abs(s.power - before.power) < .002 &&
                    std::abs(s.induced - before.induced) < .002,
                "audible cut");
    }
}

Run flyAt(const ApproachTrack &track, Airfield site, int fps, Timeline::Speed speed, double begin) {
    Run run;
    run.take(track, begin, site);
    int64_t total = 0;
    for (int frame = 1; total < 3'000'000'000; ++frame) {
        int64_t now = int64_t(frame) * 1'000'000'000 / fps;
        run.clock.advance(now - total, speed, [&](int64_t tick) {
            if (tick == 7 || tick == 252) {
                run.flaps();
            }
            Pilot input{.pitch = tick < 320 ? .45 : 0., .roll = tick > 510 ? .08 : 0., .boost = 1.};
            require(!run.step(input, site), "unexpected reset under power");
        });
        total = now;
        auto first = run.preview(site);
        auto second = run.preview(site);
        require(norm2(first.flight.centre - second.flight.centre) == 0. &&
                    first.flight.phase == second.flight.phase && !run.recovery,
                "preview changed state");
        require(std::isfinite(length(first.flight.velocity)), "non-finite velocity");
    }
    return run;
}

void split(const ApproachTrack &track, Airfield site) {
    using Speed = Timeline::Speed;
    for (auto at : {4.123, 29.3}) {
        for (auto speed : {Speed::quarter, Speed::normal, Speed::fourfold}) {
            auto low = flyAt(track, site, 24, speed, at);
            auto high = flyAt(track, site, 511, speed, at);
            auto &a = low.state, &b = high.state;
            auto e = a.seat.view(a.flight, 0.), f = b.seat.view(b.flight, 0.);
            require(low.time() == high.time() && norm2(e.camera.eye - f.camera.eye) == 0. &&
                        norm2(e.camera.axes.up - f.camera.axes.up) == 0. && e.phase == f.phase &&
                        a.gear.rimSpeed == b.gear.rimSpeed,
                    "display changed physics or eye");
        }
    }
}

void crash(const ApproachTrack &track, Airfield site) {
    Run run;
    run.take(track, 0., site);
    for (int i = 0; i < 8 * Timeline::hz && !run.recovery; ++i) {
        run.step({.pitch = -1.}, site);
    }
    require(run.recovery > 0, "dive crossed the surface");
    auto hit = run.state.flight.centre;
    while (!run.step({}, site)) {
        require(run.recovery > 0, "failed to rejoin");
    }
    auto p = run.state.flight.centre;
    require(p.x == hit.x && p.y == hit.y && p.z >= site.ground(hit.x, hit.y) + 200.,
            "not above impact");
    for (int i = 0; i < 8 * Timeline::hz; ++i) {
        require(!run.step({}, site) && !run.recovery, "repeated crash");
    }
    run.state.flight.centre.x = site.west + 255.;
    require(run.step({}, site) && site.margin(run.state.flight.centre) > 256., "edge recovery");
    require(run.state.flight.velocity.x > 0. && !run.step({}, site), "edge loop");
}
} // namespace
int main() {
    ApproachTrack track;
    test::Site world;
    Airfield site(world);
    sampleCuts(track, world, site);
    split(track, site);
    crash(track, site);
    std::puts("Traveler · handoff, load, 24/511 Hz rendering, impact and boundary recovery passed");
}
