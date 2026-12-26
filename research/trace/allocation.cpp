#include "trace.hpp"
#include <cstdio>
#include <sys/resource.h>

// GNU ld redirects the executable's ordinary C++ new and new[] calls here.
// No changes to the game allocator or process-wide preload are needed.
namespace {
unsigned long calls{};
}

extern "C" void *__real__Znwm(size_t);
extern "C" void *__real__Znam(size_t);

extern "C" void *__wrap__Znwm(size_t bytes) {
    ++calls;
    return __real__Znwm(bytes);
}

extern "C" void *__wrap__Znam(size_t bytes) {
    ++calls;
    return __real__Znam(bytes);
}

int main(int argc, char **) {
    using namespace fly;
    Trace log(2 << 20, argc > 1);
    const auto init = calls;
    auto state = launch({0, 0, 1400}, .3);
    TraceInput input;
    log.begin(state);

    struct rusage start {
    }, end{};

    getrusage(RUSAGE_THREAD, &start);
    for (unsigned i = 0; i < 14400; ++i) {
        double t = double(i) * Timeline::step;
        input.pilot.roll = .05 * std::cos(t);
        input.view = {(i / 2400) % 6, .05 * t, .2 * std::sin(t), rad(64), 12.};
        input.world.weather.cover = .3 + .2 * std::sin(t);
        integrate(state, input.pilot, {5., std::sin(3 * t), 1.}, Timeline::step);
        if (!log.push(state, input)) {
            return 1;
        }
        if (i % 4 == 0) {
            input.world.measuredGain = 12. + .1 * std::cos(t);
            input.world.measuredShutter = .00035 + .00001 * std::cos(t);
            input.world.measuredCompression = .5f + .2f * std::sin(float(t));
            if (!log.stamp({input.world.measuredGain, input.world.measuredShutter, 0., 0.,
                            input.world.measuredCompression})) {
                return 1;
            }
        }
    }
    const auto record = calls;
    Playback p(log);
    for (uint64_t i = 0; i < log.frames(60000, 1001); ++i) {
        p.frame(i, 60000, 1001);
    }
    p.at(5291);
    p.at(log.ticks() - 13);
    log.verify();
    const auto replay = calls;
    getrusage(RUSAGE_THREAD, &end);
    std::printf("C++ new/new[] during init %lu, record %lu, playback and verify %lu. "
                "Post-construction thread faults %ld minor and %ld major\n",
                init, record - init, replay - record, end.ru_minflt - start.ru_minflt,
                end.ru_majflt - start.ru_majflt);
    return init > 0 && record == init && replay == record ? 0 : 1;
}
