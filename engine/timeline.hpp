#pragma once
#include <algorithm>
#include <cstdint>

namespace fly {
// Nanoseconds in, fixed ticks out. Store a rational sub-tick fraction
// so splitting a given interval across more frames changes no ticks.
struct Timeline {
    static constexpr int hz = 240;
    static constexpr double step = 1. / hz;
    static constexpr int64_t limit = 100'000'000; // wall nanoseconds
    static constexpr int64_t denominator = 4'000'000'000;
    enum class Speed : int {
        paused = 0,
        quarter = 1,
        half = 2,
        normal = 4,
        twice = 8,
        fourfold = 16
    };
    int64_t tick{};
    int64_t remainder{};
    int64_t lost{}; // wall nanoseconds, excluding deliberate pauses

    double now() const { return double(tick) * step; }

    double fraction() const { return double(remainder) / denominator; }

    double lead() const { return fraction() * step; }

    double shown() const { return now() + lead(); }

    template <class F> void advance(int64_t elapsed, Speed speed, F &&onTick) {
        if (elapsed <= 0 || speed == Speed::paused) {
            return;
        }
        if (elapsed > limit) {
            lost += elapsed - limit;
            elapsed = limit;
        }
        remainder += elapsed * hz * int(speed);
        while (remainder >= denominator) {
            onTick(tick);
            ++tick;
            remainder -= denominator;
        }
    }
};
} // namespace fly
