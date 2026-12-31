#include "trace.hpp"
#include "renderer.hpp"
#include <bit>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <unistd.h>

namespace {
using namespace fly;

void require(bool ok, const char *reason) {
    if (!ok) {
        throw std::runtime_error(reason);
    }
}

template <class F> void reject(F attempt, const char *reason) {
    try {
        attempt();
    } catch (const std::exception &) {
        return;
    }
    throw std::runtime_error(reason);
}

bool same(double a, double b) {
    return std::bit_cast<uint64_t>(a) == std::bit_cast<uint64_t>(b);
}

bool same(V3 a, V3 b) {
    return same(a.x, b.x) && same(a.y, b.y) && same(a.z, b.z);
}

bool same(Pilot a, Pilot b) {
    return same(a.pitch, b.pitch) && same(a.roll, b.roll) && same(a.yaw, b.yaw) &&
           same(a.boost, b.boost) && same(a.brake, b.brake) && a.cruise == b.cruise &&
           a.level == b.level && a.surge == b.surge && a.agile == b.agile;
}

bool same(const Airframe &a, const Airframe &b) {
    auto &c = a.controls, &d = b.controls;
    return same(a.location.x, b.location.x) && same(a.location.y, b.location.y) &&
           same(a.location.z, b.location.z) && same(a.velocity, b.velocity) &&
           same(a.pose.w, b.pose.w) && same(a.pose.v, b.pose.v) && same(a.rates, b.rates) &&
           same(c.stick.value, d.stick.value) && same(c.stick.rate, d.stick.rate) &&
           same(c.power.value, d.power.value) && same(c.power.rate, d.power.rate) &&
           same(c.flaps.value, d.flaps.value) && same(c.flaps.rate, d.flaps.rate) &&
           same(a.separation, b.separation) && same(a.actuators, b.actuators) &&
           same(a.load, b.load) && same(a.thrust, b.thrust) && same(a.speed, b.speed) &&
           same(a.alpha, b.alpha) && same(a.beta, b.beta) && same(a.wind, b.wind) &&
           same(a.power, b.power) && same(a.rpm, b.rpm) && same(a.rotorPhase, b.rotorPhase) &&
           same(a.pathSlope, b.pathSlope) && same(a.lever, b.lever) && same(a.boost, b.boost);
}

bool same(const TraceWorld &a, const TraceWorld &b) {
    return a.region == b.region && a.route == b.route && same(a.light.sun, b.light.sun) &&
           same(a.sensor.compression, b.sensor.compression) &&
           same(a.measuredCompression, b.measuredCompression) &&
           same(a.light.exposure, b.light.exposure) && same(a.density, b.density) &&
           same(a.weather.wind, b.weather.wind) && same(a.weather.offset, b.weather.offset) &&
           same(a.weather.base, b.weather.base) && same(a.weather.cover, b.weather.cover) &&
           same(a.weather.ice, b.weather.ice) && same(a.wind.speed, b.wind.speed) &&
           same(a.wind.fetch, b.wind.fetch) && same(a.wind.direction, b.wind.direction) &&
           same(a.gustOffset, b.gustOffset) && same(a.timeOffset, b.timeOffset) &&
           same(a.strength, b.strength) && same(a.turbulence, b.turbulence) &&
           a.sensor.automatic == b.sensor.automatic &&
           same(a.sensor.compensation, b.sensor.compensation) &&
           same(a.sensor.shutter, b.sensor.shutter) && a.temporal == b.temporal &&
           same(a.measuredGain, b.measuredGain) && same(a.measuredShutter, b.measuredShutter);
}

bool same(const TraceSample &a, const TraceSample &b) {
    auto &x = a.input.view, &y = b.input.view;
    auto u = a.stabilization.memory(), v = b.stabilization.memory();
    return a.segment == b.segment && same(a.aircraft, b.aircraft) && same(u.lag, v.lag) &&
           same(u.angle, v.angle) && same(a.input.pilot, b.input.pilot) &&
           same(a.input.world, b.input.world) && x.mount == y.mount && same(x.pan, y.pan) &&
           same(x.tilt, y.tilt) && same(x.verticalFov, y.verticalFov) &&
           same(x.distance, y.distance) && a.tick == b.tick && a.cut == b.cut &&
           same(a.fraction, b.fraction);
}

std::vector<TraceSample> script(Trace &log, bool extended = false) {
    constexpr uint32_t n = 240 * 18 + 37;
    std::vector<TraceSample> reference;
    reference.reserve(n + 1);
    TraceSample s;
    s.aircraft = launch({-4400, 9230, 1450}, rad(113), rad(5), rad(13), 132.);
    if (extended) {
        s.aircraft.boost = .375;
        s.aircraft.actuators.surge = true;
        s.aircraft.actuators.agile = true;
    }
    s.cut = true;
    s.tick = 0x10000009dull;
    s.input.pilot.yaw = -0.;
    s.stabilization.advance({.23, .9, -.3});
    s.stabilization.advance(s.aircraft.rates);
    log.begin(s.aircraft, s.input, s.tick, s.stabilization.memory());
    reference.push_back(s);
    for (uint32_t i = 1; i <= n; ++i) {
        double t = i * Timeline::step;
        auto &in = s.input;
        in.pilot = {.21 * std::sin(1.7 * t),
                    .4 * std::sin(.9 * t),
                    i % 11 ? .2 * std::cos(t) : -0.,
                    .3 * (1. + std::cos(2 * t)),
                    .1 * (1. + std::sin(3 * t)),
                    (i % 449) > 31,
                    (i % 301) > 270};
        if (i % 3 == 0) {
            in.view = {(i / 133) % 6, std::remainder(.9 * t, 2 * pi), rad(8.) * std::sin(t),
                       rad(56.) + .3 * std::cos(t), 9 + std::sin(2 * t)};
        }
        auto &w = in.world;
        if (i % 7 == 0) {
            w.light = {orientation(rad(238) + .1 * t, rad(5) + .005 * t).forward, 12. + t};
            w.weather = {{1. + .05 * t, 5., .2}, {235 + t, .2 * t, -5}, 2024. + t, .2 + .02 * t};
            w.wind = {4.7 + .05 * t, 7500 + t, orientation(.1 * t).forward};
            w.gustOffset = {.1 * t, .2 * t, .3 * t};
            w.sensor = {i % 2 == 0, -.5 + .01 * t, .001 + .0001 * t};
            w.sensor.compression = .25f + float(i % 4) * .125f;
            w.measuredCompression = float(i % 127) / 128.f;
            w.temporal = (i % 511) < 401;
            w.route = (i / 301) % 8;
            w.density = 192. + .5 * t;
            w.strength = .7 + .03 * t;
            w.turbulence = .95 + .01 * t;
            w.measuredGain = 11. + .01 * t;
            w.measuredShutter = .0006 + .00001 * t;
        }
        if (extended) {
            // Hold past full deployment, brake while still engaged, then coast.
            in.pilot.surge = i % 719 < 427;
            if (i % 719 < 400) {
                in.pilot.brake = 0.;
            }
            in.pilot.agile = i % 239 < 121;
            w.weather.ice = double(i % 257) / 256.;
        }
        V3 wind{3. + .25 * std::cos(t), std::sin(.7 * t), .33 * std::cos(t * 3)};
        s.cut = i == 741 || i == 960 || i == 1721 || i == 2399;
        if (s.cut) {
            ++w.region;
            s.segment = i;
            w.timeOffset = t * 10.;
            s.aircraft =
                launch({-4000. + i, 6900, 800}, rad(-14), 0, rad(35), 115., wind, in.pilot);
            s.stabilization = RigStabilizer(s.aircraft.rates);
            s.tick = i == 1721 ? s.tick + 1 : 0;
        } else {
            integrate(s.aircraft, in.pilot, wind, Timeline::step);
            s.stabilization.advance(s.aircraft.rates);
            ++s.tick;
        }
        require(log.push(s.aircraft, in, i == 1721, s.tick), "script exceeded trace budget");
        reference.push_back(s);
    }
    return reference;
}

void trajectories(const Trace &log, const std::vector<TraceSample> &ref) {
    require(log.ticks() + 1 == ref.size(), "wrong trace duration");
    log.verify();
    Playback p(log);
    for (uint32_t i = 0; i <= log.ticks(); ++i) {
        require(same(p.at(i), ref[i]), "sequential replay mismatch");
    }
    uint32_t rng = 2157;
    for (int i = 0; i < 2048; ++i) {
        rng = rng * 1664525u + 1013904223u;
        uint32_t tick = rng % (log.ticks() + 1);
        require(same(p.at(tick), ref[tick]), "random replay mismatch");
    }
    for (int hz : {30, 59, 60, 143, 240, 500, 1650}) {
        Timeline clock;
        int64_t prior{};
        for (int i = 1; i <= 18 * hz; ++i) {
            int64_t now = i * 1'000'000'000ll / hz;
            clock.advance(now - prior, Timeline::Speed::normal, [&](int64_t tick) {
                require(same(p.at(uint32_t(tick + 1)), ref[tick + 1]),
                        "display cadence changed flight");
            });
            prior = now;
        }
        require(clock.tick == 18 * 240, "wrong final tick");
    }

    for (auto [rate, scale] :
         {std::pair{24u, 1u}, {60u, 1u}, {60000u, 1001u}, {24000u, 1001u}, {500u, 1u}, {17u, 3u}}) {
        uint64_t n = log.frames(rate, scale);
        require(n * 240 * scale >= uint64_t(log.ticks()) * rate &&
                    (n - 1) * 240 * scale < uint64_t(log.ticks()) * rate,
                "wrong video length");
        for (uint64_t i = 0; i < n; ++i) {
            uint64_t t = i * 240 * scale;
            auto sample = p.frame(i, rate, scale);
            auto const &a = ref[t / rate];
            if (t % rate == 0) {
                require(same(sample, a), "integral frame changed state");
            } else {
                const auto &b = ref[t / rate + 1];
                double f = double(t % rate) / rate;
                auto state = a.aircraft;
                auto rig = a.stabilization;
                if (!b.cut) {
                    integrate(state, b.input.pilot, b.aircraft.wind, f * Timeline::step);
                    rig.advance(state.rates, f * Timeline::step);
                }
                require(same(sample.fraction, f) && sample.tick == a.tick,
                        "fractional clock drift");
                require(same(sample.aircraft, state), "fractional frame changed flight");
                require(same(sample.stabilization.correction(), rig.correction()),
                        "fractional camera mismatch");
                if (b.cut || a.input.view.mount != b.input.view.mount) {
                    require(same(sample.input.view.pan, a.input.view.pan), "camera crosses a cut");
                }
            }
        }
        require(same(p.at(log.ticks()), ref.back()), "render fed back into simulation");
    }
    reject([&] { p.at(log.ticks() + 1); }, "accepted tick past end");
    reject([&] { p.frame(UINT64_MAX, UINT32_MAX, UINT32_MAX); }, "accepted overflowing frame");
    reject([&] { p.frame(0, 0, 1); }, "accepted zero frame rate");
    reject([&] { log.frames(0, 0); }, "accepted invalid timebase");
    auto &s = p.at(1234);
    Scene scene;
    s.apply(scene);
    auto w = TraceWorld::capture(scene, s.input.world.region, s.input.world.timeOffset,
                                 {s.input.world.measuredGain, s.input.world.measuredShutter, 0., 0.,
                                  s.input.world.measuredCompression});
    w.strength = s.input.world.strength;
    w.turbulence = s.input.world.turbulence;
    w.route = s.input.world.route;
    require(same(w, s.input.world), "scene mapping mismatch");
    require(scene.time == s.input.world.timeOffset + s.seconds(), "scene phase mismatch");
    s.apply(scene, true);
    require(!scene.sensor.automatic && same(scene.light.exposure, w.measuredGain) &&
                same(scene.sensor.compression, w.measuredCompression) &&
                same(scene.sensor.shutter, w.measuredShutter) && scene.sensor.compensation == 0.,
            "exposure lock mismatch");
}

void limits() {
    Trace log(1150);
    reject([&] { Playback p(log); }, "empty trace is playable");
    reject([&] { log.begin({}, {}, -1); }, "negative tick accepted");
    reject([&] { Trace::load(nullptr); }, "null file path accepted");
    reject([] { Trace small(100); }, "impossibly small budget accepted");
    auto state = launch({0., 0., 640.}, .4);
    log.begin(state);
    unsigned n = 0;
    for (;;) {
        integrate(state, {}, {}, Timeline::step);
        if (!log.push(state, {})) {
            break;
        }
        ++n;
    }
    require(n && n == log.ticks() && !log.push(state, {}), "exhaustion dropped a tick");
    log.verify();
    log.begin(state);
    reject([&] { (void)log.push(state, {}, false, -2); }, "negative explicit tick accepted");
    reject([&] { log.save(""); }, "empty file path accepted");
    require(log.ticks() == 0 && log.frames() == 0, "reuse failed");
    auto next = state;
    integrate(next, {}, {}, Timeline::step);
    next.controls.power.rate = std::nextafter(next.controls.power.rate, 1.);
    require(log.push(next, {}), "no space after reuse");
    reject([&] { log.verify(); }, "undetected single-bit divergence in final spring");
    Trace wrong(32768);
    wrong.begin(state);
    for (uint32_t i = 1; i <= Trace::stride + 1; ++i) {
        integrate(state, {}, {}, Timeline::step);
        auto copy = state;
        if (i == Trace::stride) {
            copy.actuators.level = !copy.actuators.level;
        }
        require(wrong.push(copy, {}), "checkpoint test capacity");
    }
    reject([&] { wrong.verify(); }, "checkpoint silently hid divergence");
    wrong.begin(state);
    auto turn = state;
    integrate(turn, {}, {}, Timeline::step);
    turn.lever += .00001;
    require(wrong.push(turn, {}), "cut test capacity");
    require(wrong.push(state, {}, true), "cut test replacement");
    reject([&] { wrong.verify(); }, "cut silently hid lever divergence");
    wrong.begin(state);
    auto missed = state;
    integrate(missed, {}, {}, Timeline::step);
    missed.boost = std::nextafter(missed.boost, 1.);
    require(wrong.push(missed, {}), "boost test capacity");
    reject([&] { wrong.verify(); }, "undetected single-bit boost divergence");
}

void presentation() {
    Trace log(8192);
    TraceInput a;
    a.view = {4, rad(179.), rad(2.), rad(60.), 10.};
    a.world.weather.cover = .1;
    a.world.weather.ice = .25;
    a.world.light.sun = north;
    a.world.measuredGain = 12.;
    a.world.measuredShutter = .00025;
    a.world.measuredCompression = .125f;
    auto start = launch({0., 0., 850.}, .3);
    log.begin(start, a);
    TraceInput b = a;
    b.pilot.roll = .7;
    b.view = {4, rad(-179.), rad(6.), rad(62.), 20.};
    b.world.weather.cover = .9;
    b.world.weather.ice = .75;
    b.world.light.sun = east;
    b.world.measuredGain = 16.;
    b.world.measuredShutter = .00075;
    b.world.measuredCompression = .375f;
    auto next = start;
    integrate(next, b.pilot, {}, Timeline::step);
    require(log.push(next, b), "presentation capacity");
    require(log.push(start, a, true, 0), "presentation cut");
    Playback p(log);
    auto s = p.frame(1, 480);
    require(s.input.view.pan == pi && s.input.view.distance == 15. && same(s.input.pilot, b.pilot),
            "fractional camera or command mismatch");
    require(s.input.world.measuredGain == 14. && s.input.world.measuredShutter == .0005 &&
                s.input.world.measuredCompression == .25f && s.input.world.weather.cover == .5 &&
                s.input.world.weather.ice == .5 &&
                norm2(s.input.world.light.sun - unit(east + north)) < 1.e-26,
            "fractional metering or atmosphere mismatch");
    auto c = p.frame(3, 480);
    require(c.segment == 0 && same(c.aircraft, next) && same(c.input.world, b.world),
            "fractional frame crossed a replacement");
    require(p.at(2).segment == 2, "missed cut index");
}

struct Temporary {
    std::string name = ".cache/trace/test-" + std::to_string(getpid()) + ".eft";

    ~Temporary() { std::remove(name.c_str()); }

    const char *path() const { return name.c_str(); }
};

void headMotion() {
    Trace log(8192);
    TraceInput input;
    input.world.sensor.glasses = true;
    Airframe a = launch({0., 0., 2500.}, 0.);
    HeadMotion head;
    input.view.pan = rad(86.);
    for (int i = 0; i < 42; ++i) {
        head.advance(a, a, input.view.pan, 0., true);
    }
    log.begin(a, input, 0, {}, &head);
    std::vector<HeadMotion> saved{head};
    for (int i = 1; i <= 360; ++i) {
        auto prev = a;
        if (i == 63) {
            input.view.pan = rad(-61.);
        }
        input.view.snap = i == 215;
        if (input.view.snap) {
            input.view.pan = rad(5.);
        }
        integrate(a, input.pilot, {}, Timeline::step);
        if (input.view.snap) {
            head = HeadMotion(input.view.pan, 0.);
        } else {
            head.advance(prev, a, input.view.pan, 0., true);
        }
        require(log.push(a, input, false, i, &head), "Head checkpoint capacity");
        saved.push_back(head);
    }
    Temporary file;
    log.save(file.path());
    auto archive = Trace::load(file.path());
    archive.verify();
    Playback p(archive);
    for (int i = 360; i >= 0; --i) {
        auto &got = p.at(i).head;
        auto &ref = saved[i];
        require(same(got.pan.value, ref.pan.value) && same(got.pan.rate, ref.pan.rate) &&
                    same(got.turn.value, ref.turn.value) &&
                    same(got.panAcceleration, ref.panAcceleration) &&
                    same(got.tiltAcceleration, ref.tiltAcceleration) &&
                    same(got.twist.value, ref.twist.value) &&
                    same(got.twist.rate, ref.twist.rate) &&
                    same(got.shoulder.value, ref.shoulder.value),
                "Mid-glance checkpoint changed");
    }
    // A valid checksum and a one-bit displacement error must not pass
    // either of the two historical interpretations of this checkpoint.
    log.begin(a, input, 0, {}, &head);
    for (unsigned i = 1; i <= Trace::stride; ++i) {
        auto prev = a;
        integrate(a, input.pilot, {}, Timeline::step);
        head.advance(prev, a, input.view.pan, 0., true);
        if (i == Trace::stride) {
            head.turn.value.x = std::nextafter(head.turn.value.x, 1.);
        }
        require(log.push(a, input, false, i, &head), "Head checkpoint capacity");
    }
    log.save(file.path());
    reject([&] { Trace::load(file.path()).verify(); }, "Undetected single-bit head divergence");
    head.pan.rate = NAN;
    log.begin(a, input, 0, {}, &head);
    log.save(file.path());
    reject([&] { Trace::load(file.path()); }, "Non-finite head accepted");
    Trace tiny(760);
    reject([&] { tiny.begin(a, input, 0, {}, &head); }, "Insufficient snapshot budget accepted");
}

void directAngles() {
    Trace log(8192);
    TraceInput input;
    input.view.mount = 5;
    auto a = launch({0., 0., 2000.}, .4);
    log.begin(a, input);
    for (unsigned i = 1; i <= Trace::stride + 1; ++i) {
        input.view.pan += .004;
        integrate(a, input.pilot, {}, Timeline::step);
        require(log.push(a, input), "Exterior checkpoint capacity");
    }
    Playback sequential(log), seek(log);
    sequential.at(Trace::stride - 1);
    auto &live = sequential.at(Trace::stride);
    auto &jump = seek.at(Trace::stride);
    require(same(live.head.pan.value, jump.head.pan.value) &&
                same(live.head.pan.rate, jump.head.pan.rate) &&
                same(live.head.pan.value, live.input.view.pan),
            "Omitted exterior head differs across a seek");
}

void legacy(const char *path) {
    auto log = Trace::load(path);
    log.verify();
    Playback playback(log);
    for (uint32_t i = 0; i <= log.ticks(); ++i) {
        const auto &s = playback.at(i);
        const auto &a = s.aircraft;
        require(!s.input.pilot.surge && !s.input.pilot.agile && !a.actuators.surge &&
                    !a.actuators.agile && same(a.boost, 0.) && same(s.input.world.weather.ice, 0.),
                "legacy trace enabled new features");
    }
    Temporary tmp;
    log.save(tmp.path());
    auto bytes = [](const char *name) {
        std::ifstream in(name, std::ios::binary);
        return std::vector<char>(std::istreambuf_iterator<char>(in), {});
    };
    require(bytes(path) == bytes(tmp.path()), "legacy archive changed");
    std::printf("Legacy EFT3 · %s · %u ticks · verified and byte-identical\n", path, log.ticks());
}

void fractions() {
    constexpr double tiny = std::numeric_limits<double>::denorm_min();
    const double values[]{0., -0., tiny, .125, std::nextafter(1., 0.), 1.};
    Temporary tmp;
    Trace log(128u << 10);
    std::vector<std::pair<Airframe, TraceInput>> saved;
    for (unsigned flags = 0; flags < 16; ++flags) {
        TraceInput input;
        auto &p = input.pilot;
        p.cruise = flags & 1;
        p.level = flags & 2;
        p.surge = flags & 4;
        p.agile = flags & 8;
        auto state = launch({150., 80., 1700.}, .3);
        state.actuators = p;
        for (size_t i = 0; i < std::size(values); ++i) {
            state.boost = values[i];
            input.world.weather.ice = values[std::size(values) - 1 - i];
            if (saved.empty()) {
                log.begin(state, input);
            } else {
                require(log.push(state, input, true), "fraction capacity");
            }
            saved.emplace_back(state, input);
        }
    }
    log.save(tmp.path());
    auto disk = Trace::load(tmp.path());
    disk.verify();
    Playback playback(disk);
    for (size_t i = 0; i < saved.size(); ++i) {
        const auto &[state, input] = saved[i];
        auto &s = playback.at(uint32_t(i));
        require(same(s.input.pilot, input.pilot) && same(s.aircraft, state) &&
                    same(s.input.world.weather.ice, input.world.weather.ice),
                "lost mode or fraction bit");
    }
    TraceInput invalid;
    invalid.world.weather.ice = -tiny;
    reject([&] { log.begin({}, invalid); }, "accepted negative ice fraction");
    Airframe bad;
    bad.boost = std::nextafter(1., 2.);
    reject([&] { log.begin(bad); }, "accepted out-of-range boost");
}

void metering() {
    Trace live(1 << 20), direct(1 << 20);
    auto state = launch({0., 0., 1200.}, .3);
    require(!live.stamp({}), "stamped empty stream");
    TraceInput input;
    for (unsigned i = 0; i < 2048; ++i) {
        bool cut = i == 667 || i == 1560;
        if (i % 7) {
            input.pilot.roll = .7 * std::sin(i * .05);
        }
        input.world.sensor.automatic = i % 11 != 0;
        input.pilot.surge = i % 269 < 131;
        input.pilot.agile = i % 159 < 127;
        input.world.weather.ice = double(i % 65) / 64.;
        input.world.sensor.compression = i % 19 == 0 ? 1.f : -0.f;
        input.world.temporal = i % 13 != 0;
        if (i % 11 == 0) {
            input.view = {i % 6, .0001 * i, rad(3.), rad(72.), 17.};
            input.world.weather.offset = {.2 * i, .3 * i, .4 * i};
            input.world.weather.wind = {1., 0., -0.};
            input.world.wind.speed = i;
            input.world.wind.fetch = .02 * i;
            input.world.route = i & 7;
        }
        if (i && !cut) {
            integrate(state, input.pilot, {}, Timeline::step);
        }
        if (!i) {
            live.begin(state, input);
        } else {
            require(live.push(state, input, cut), "meter capacity");
        }
        if (i % 3 != 1 || cut) {
            Exposure e{.3 + std::cos(i * .0007), .001 + .0002 * std::cos(i * .002)};
            e.compression = i % 23 == 0 ? 0.f : float(i % 1024) / 1024.f;
            if (i % 5 == 0) {
                e.shutter = input.world.measuredShutter;
            }
            if (i % 7 == 0) {
                e.gain = input.world.measuredGain;
            }
            require(live.stamp({-0., std::numeric_limits<double>::max()}) && live.stamp(e) &&
                        live.stamp(e),
                    "repeated stamp");
            input.world.measuredGain = e.gain;
            input.world.measuredShutter = e.shutter;
            input.world.measuredCompression = e.compression;
        }
        if (!i) {
            direct.begin(state, input);
        } else {
            require(direct.push(state, input, cut), "direct meter capacity");
        }
    }
    Temporary tmp;
    auto read = [&](const Trace &log) {
        log.save(tmp.path());
        std::ifstream in(tmp.path(), std::ios::binary);
        return std::vector<char>(std::istreambuf_iterator<char>(in), {});
    };
    auto original = read(direct);
    require(original == read(live), "deferred meter changed stream");
    auto loaded = Trace::load(tmp.path());
    loaded.verify();
    require(!loaded.stamp({}), "modified a loaded trace");

    Trace exact(760); // One snapshot plus a two-byte tick with unchanged input.
    exact.begin(state);
    integrate(state, {}, {}, Timeline::step);
    require(exact.push(state, {}), "meter boundary tick");
    original = read(exact);
    require(!exact.stamp({1., .0007}) && read(exact) == original,
            "meter overflow changed saved prefix");
    exact.verify();
}

// Probe the lossless codec separately from flight magnitudes. Repeated values,
// interrupted ramps, sign flips, subnormals and exponent changes stress both
// predictors, including zero-byte fourth differences and 8-byte residuals.
void residuals() {
    Trace log(1 << 20);
    auto state = launch({0, 0, 1300}, .3);
    TraceInput input;
    log.begin(state, input);
    std::vector<TraceInput> reference{input};
    constexpr double tiny = std::numeric_limits<double>::denorm_min();
    constexpr double huge = std::numeric_limits<double>::max();
    constexpr double signs[] = {-0., 0., -tiny, tiny, -huge, huge, -1., 1.};
    uint64_t rng = 384;
    for (unsigned i = 1; i <= 4096; ++i) {
        rng = rng * 6364136223846793005ull + 1;
        auto &w = input.world;
        w.gustOffset = {signs[i % 8], signs[(i >> 4) % 8],
                        std::bit_cast<double>(rng & 0xffefffffffffffffull)};
        w.weather.offset = {double(i), double(i * i), double(i) * i * i};
        w.measuredShutter = std::bit_cast<double>(0x3f50624dd2f1a9fcull + i);
        w.temporal = bool(i & 1);
        if (i % 5 == 0) {
            input.view.distance = i & 32 ? 10. : 147.;
        }
        integrate(state, input.pilot, {}, Timeline::step);
        require(log.push(state, input), "residual capacity");
        reference.push_back(input);
    }
    Temporary tmp;
    log.save(tmp.path());
    auto copy = Trace::load(tmp.path());
    Playback p(copy);
    copy.verify();
    for (unsigned i = 0; i < reference.size(); ++i) {
        const auto &s = p.at(i);
        require(same(s.input.world, reference[i].world) &&
                    same(s.input.view.distance, reference[i].view.distance),
                "lossless residual codec changed bits");
    }
}

void file(const Trace &log, const std::vector<TraceSample> &ref) {
    Temporary tmp;
    log.save(tmp.path());
    auto size = std::filesystem::file_size(tmp.path());
    require(size == log.bytes(), "wrong archive size");
    auto loaded = Trace::load(tmp.path());
    require(loaded.bytes() == size, "archive size changed on load");
    trajectories(loaded, ref);
    reject([&] { Trace::load(tmp.path(), 700); }, "ignored load budget");
    auto read = [&] {
        std::ifstream in(tmp.path(), std::ios::binary);
        return std::vector<char>(std::istreambuf_iterator<char>(in), {});
    };
    auto bytes = read();
    loaded.save(tmp.path());
    require(read() == bytes, "second save changed file bits");
    auto corrupt = [&](size_t n) {
        std::ofstream out(tmp.path(), std::ios::binary | std::ios::trunc);
        out.write(bytes.data(), n);
        out.close();
        reject([&] { Trace::load(tmp.path()); }, "damaged archive accepted");
    };
    for (size_t pos : {size_t(0), size_t(7), size_t(8), size_t(16), size / 2, size - 1}) {
        bytes[pos] ^= 1;
        corrupt(size);
        bytes[pos] ^= 1;
    }
    for (size_t n : {size_t(0), size_t(16), size / 2, size - 1}) {
        corrupt(n);
    }
    Trace invalid(8192);
    TraceInput in;
    in.world.weather.cover = NAN;
    invalid.begin({}, in);
    invalid.save(tmp.path());
    reject([&] { Trace::load(tmp.path()); }, "non-finite weather accepted");
    in.world.weather.cover = 0.;
    in.world.measuredCompression = 1.01f;
    invalid.begin({}, in);
    invalid.save(tmp.path());
    reject([&] { Trace::load(tmp.path()); }, "out-of-range compression accepted");
}
} // namespace

int main(int argc, char **argv) try {
    std::filesystem::create_directories(".cache/trace");
    Trace log(2 << 20);
    auto reference = script(log);
    trajectories(log, reference);
    limits();
    presentation();
    headMotion();
    directAngles();
    file(log, reference);
    residuals();
    metering();
    if (argc >= 2) {
        log.save(argv[1]);
    }
    std::printf("Trace · %u ticks · %zu bytes · bit-exact sequential, 2048 random seeks, "
                "7 display cadences, 6 video rates and file round trip\n",
                log.ticks(), log.bytes());
    for (int i = 2; i < argc; ++i) {
        legacy(argv[i]);
    }
    fractions();
    auto boosted = script(log, true);
    auto reached = [&](double value) {
        return std::any_of(boosted.begin(), boosted.end(),
                           [=](const auto &s) { return s.aircraft.boost == value; });
    };
    require(reached(0.) && reached(1.), "missing boost endpoints");
    trajectories(log, boosted);
    file(log, boosted);
    std::printf("Boost, agile and ice · %u ticks · %zu bytes · bit-exact replay\n", log.ticks(),
                log.bytes());
    return 0;
} catch (const std::exception &e) {

    std::fprintf(stderr, "Trace failed · %s\n", e.what());
    return 1;
}
