#include "trace.hpp"
#include "wind.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <unistd.h>
#include <zstd.h>

namespace {
using namespace fly;
using Clock = std::chrono::steady_clock;
constexpr uint32_t n = 60 * Timeline::hz;

struct Timing {
    std::vector<double> samples;

    Timing() {
        samples.resize(n + 1);
        samples.clear();
    }

    void mark(Clock::time_point start) {
        auto end = Clock::now();
        samples.push_back(std::chrono::duration<double, std::nano>(end - start).count());
    }

    void report(const char *what) {
        double mean = 0;
        for (auto v : samples) {
            mean += v;
        }
        mean /= samples.size();
        std::sort(samples.begin(), samples.end());
        auto q = [&](double f) { return samples[size_t(f * (samples.size() - 1))]; };
        std::printf("  %-23s %7zu %9.1f %8.0f %8.0f %8.0f %8.0f %9.0f\n", what, samples.size(),
                    mean, q(.5), q(.95), q(.99), q(.999), samples.back());
    }
};

enum class Pattern { steady, wind, flight, motion };

std::vector<TraceSample> run(const Terrain &field, Pattern pattern) {
    std::vector<TraceSample> out;
    out.reserve(n + 1);
    Wind wind;
    if (pattern == Pattern::steady) {
        wind.strength = 0.;
    }
    Point start{-4400., 9230., 1720.};
    TraceSample s;
    s.aircraft = launch(start, rad(113), rad(0), rad(0), 125., wind.sample(field, start, 0.));
    s.input.world.strength = wind.strength;
    s.input.world.sensor.automatic = true;
    out.push_back(s);
    double clearance = start.z;
    for (uint32_t i = 1; i <= n; ++i) {
        auto &in = s.input;
        double t = i * Timeline::step;
        if (pattern >= Pattern::flight) {
            if (i % 2 == 0) {
                in.pilot = {.007 * std::sin(.6 * t), .127 * std::cos(.4 * t), 0.,
                            (.3 + .3 * std::cos(.7 * t)) * double(i < 2400), 0.};
            }
            if (i % 4 == 0) {
                in.view = {(i / 2400) % 6, rad(15.) * std::sin(.2 * t), rad(3.) * std::cos(.13 * t),
                           rad(60.), 16. + 2. * std::cos(.5 * t)};
                in.world.measuredGain = 12. + .1 * std::cos(.03 * t);
                in.world.measuredShutter = .00035 + .00001 * std::cos(.03 * t);
            }
        }
        if (pattern == Pattern::motion) {
            in.pilot = {.015 * std::sin(.6 * t), .16 * std::cos(.42 * t), .01 * std::sin(.3 * t),
                        .16 * (1. + std::cos(.7 * t)), .02 * (1. + std::sin(.5 * t))};
            in.view = {(i / 2400) % 6, rad(15.) * std::sin(.2 * t), rad(3.) * std::cos(.13 * t),
                       rad(60.) + .1 * std::sin(.13 * t), 16. + 2. * std::cos(.5 * t)};
            auto &w = in.world;
            w.light.sun = wind.sun = orientation(rad(180.) + .002 * t, rad(27.) + .001 * t).forward;
            w.light.exposure = 12. + .1 * std::sin(.03 * t);
            w.weather.cover = .35 + .1 * std::sin(.07 * t);
            wind.breeze.speed = 4.8 + .2 * std::sin(.01 * t);
            wind.breeze.direction = orientation(rad(65.) + .001 * t).forward;
            w.wind = wind.breeze;
            w.weather.wind = wind.aloft();
            w.measuredGain = 12. + .1 * std::cos(.03 * t);
            w.measuredShutter = .00035 + .00001 * std::cos(.03 * t);
        }
        auto flow = wind.sample(field, s.aircraft.location, (double(i) - .5) * Timeline::step);
        integrate(s.aircraft, in.pilot, flow, Timeline::step);
        s.tick = i;
        out.push_back(s);
        auto p = s.aircraft.location;
        clearance = std::min(clearance, p.z - field.ground(p));
    }
    std::printf("  Min ground clearance %.1f m, finish %.1f m/s\n", clearance, s.aircraft.speed);
    return out;
}

void archive(const Trace &log, const char *keep) {
    std::filesystem::create_directories(".cache/trace");
    auto name = keep ? std::string(keep) : ".cache/trace/size-" + std::to_string(getpid()) + ".eft";
    auto save = Clock::now();
    log.save(name.c_str());
    auto load = Clock::now();
    auto copy = Trace::load(name.c_str());
    auto done = Clock::now();
    copy.verify();
    auto verify = Clock::now();
    std::vector<char> data(log.bytes()), dest(ZSTD_compressBound(log.bytes()));
    std::ifstream in(name, std::ios::binary);
    if (!in.read(data.data(), data.size())) {
        throw std::runtime_error("Cannot read trace");
    }
    auto before = Clock::now();
    size_t z = ZSTD_compress(dest.data(), dest.size(), data.data(), data.size(), 1);
    auto after = Clock::now();
    if (ZSTD_isError(z)) {
        throw std::runtime_error("Compression failed");
    }
    std::printf("  Archive %zu bytes, %.2f B/tick, %.2f MiB/h, %.2fx smaller than raw "
                "Pilot + view + sampled wind + scene inputs\n",
                data.size(), double(data.size()) / n, 60. * data.size() / (1 << 20),
                46. * 8 * n / data.size());
    std::printf(
        "  Save %.3f ms, load %.3f ms, verify %.3f ms. Offline zstd-1 %.2f B/tick, %.3f ms\n",
        1.e3 * std::chrono::duration<double>(load - save).count(),
        1.e3 * std::chrono::duration<double>(done - load).count(),
        1.e3 * std::chrono::duration<double>(verify - done).count(), double(z) / n,
        1.e3 * std::chrono::duration<double>(after - before).count());
    if (!keep) {
        std::remove(name.c_str());
    }
}

void bench(const Terrain &field, Pattern pattern, const char *keep = nullptr,
           bool preTouch = false) {
    auto samples = run(field, pattern);
    auto before = Clock::now();
    Trace log(16 << 20, preTouch);
    auto ready = Clock::now();
    std::printf("  16 MiB arena startup %.3f ms\n",
                std::chrono::duration<double, std::milli>(ready - before).count());
    Timing record, checkpoints, replay, forward, seek, tail, cost, meter;
    log.begin(samples[0].aircraft, samples[0].input);
    for (uint32_t i = 1; i <= n; ++i) {
        auto &s = samples[i];
        auto input = s.input;
        input.world.measuredGain = samples[i - 1].input.world.measuredGain;
        input.world.measuredShutter = samples[i - 1].input.world.measuredShutter;
        input.world.measuredCompression = samples[i - 1].input.world.measuredCompression;
        auto start = Clock::now();
        if (!log.push(s.aircraft, input)) {
            throw std::runtime_error("Capacity exhausted");
        }
        auto stop = Clock::now();
        record.samples.push_back(std::chrono::duration<double, std::nano>(stop - start).count());
        if (i % Trace::stride == 0) {
            checkpoints.samples.push_back(record.samples.back());
        }
        if (pattern == Pattern::motion || (pattern == Pattern::flight && i % 4 == 0)) {
            const auto &w = s.input.world;
            auto stamp = Clock::now();
            if (!log.stamp({w.measuredGain, w.measuredShutter, 0., 0., w.measuredCompression})) {
                throw std::runtime_error("Meter stamp failed");
            }
            meter.mark(stamp);
        }
    }
    auto s = samples[0].aircraft;
    for (uint32_t i = 1; i <= n; ++i) {
        auto start = Clock::now();
        integrate(s, samples[i].input.pilot, samples[i].aircraft.wind, Timeline::step);
        forward.mark(start);
    }
    Playback p(log);
    for (uint32_t i = 1; i <= n; ++i) {
        auto start = Clock::now();
        p.at(i);
        replay.mark(start);
    }
    if (norm2(s.location - p.at(n).aircraft.location) != 0.) {
        throw std::runtime_error("CPU benchmark mismatch");
    }
    uint32_t rng = 4937;
    for (int i = 0; i < 1024; ++i) {
        rng = rng * 1664525u + 1013904223u;
        uint32_t tick = rng % (n + 1);
        auto start = Clock::now();
        auto &sample = p.at(tick);
        seek.mark(start);
        if (norm2(sample.aircraft.location - samples[tick].aircraft.location) != 0.) {
            throw std::runtime_error("Seek mismatch");
        }
    }
    for (uint32_t i = 1; i <= Trace::stride; ++i) {
        auto start = Clock::now();
        Playback fresh(log);
        fresh.at(n - i);
        tail.mark(start);
    }
    for (uint64_t i = 0; i < log.frames(60000, 1001); ++i) {
        auto start = Clock::now();
        p.frame(i, 60000, 1001);
        cost.mark(start);
    }
    record.report("record tick");
    checkpoints.report("checkpoint subset");
    if (!meter.samples.empty()) {
        meter.report("meter stamp");
    }
    forward.report("bare integrate");
    replay.report("replay + integrate");
    seek.report("random seek");
    tail.report("tail w/ fresh cursor");
    cost.report("NTSC frame");
    archive(log, keep);
}
} // namespace

int main(int argc, char **argv) try {
    Terrain field;
    field.loadFjord();
    std::printf("Recorder %zu bytes excluding arena and index, playback %zu bytes, "
                "sample %zu bytes\n",
                sizeof(Trace), sizeof(Playback), sizeof(TraceSample));
    std::puts("  Operation                count    mean ns      p50      p95      p99    p99.9     "
              "  max");
    Timing timer;
    for (uint32_t i = 0; i < n; ++i) {
        timer.mark(Clock::now());
    }
    timer.report("clock pair");
    std::puts("Steady trim, still air");
    bench(field, Pattern::steady);
    std::puts("Steady trim, terrain wind");
    bench(field, Pattern::wind);
    std::puts("120 Hz pilot, 60 Hz camera and meter, terrain wind");
    bench(field, Pattern::flight, argc > 1 ? argv[1] : nullptr);
    std::puts("240 Hz pilot, camera, meter, atmosphere, terrain wind");
    bench(field, Pattern::motion);
    std::puts("120 Hz pilot, 60 Hz camera and meter, pre-touched arena");
    bench(field, Pattern::flight, nullptr, true);
    return 0;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
