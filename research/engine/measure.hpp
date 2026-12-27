#pragma once
#include "frames.hpp"
#include "telemetry.hpp"
#include <chrono>
#include <cstdio>
#include <stdexcept>

namespace fly::research {
// Keep presentation, capture readback and encoder work out of the GPU
// measurements. Retire each slot exactly once, in submission order.
template <class Record>
void measureSequence(Frames &queue, unsigned count, unsigned warmup, Record draw) {
    if (count < framesInFlight || count > Telemetry::window) {
        throw std::invalid_argument("Unsupported sample count");
    }
    for (unsigned i = 0; i < warmup; ++i) {
        auto &slot = queue.slots[i % framesInFlight];
        slot.wait();
        draw(slot, i, true);
        slot.submit();
    }
    queue.drain();
    Telemetry stats;
    auto collect = [&](Frame &slot) { stats.push(slot.report.total, &slot.report); };
    using Clock = std::chrono::steady_clock;
    auto start = Clock::now();
    for (unsigned i = 0; i < count; ++i) {
        auto &slot = queue.slots[i % framesInFlight];
        slot.wait();
        if (i >= framesInFlight) {
            collect(slot);
        }
        draw(slot, i, false);
        slot.submit();
    }
    queue.drain();
    double seconds = std::chrono::duration<double>(Clock::now() - start).count();
    for (unsigned i = count - framesInFlight; i < count; ++i) {
        collect(queue.slots[i % framesInFlight]);
    }
    auto v = stats.stats();
    if (v.samples != count || stats.droppedMarks()) {
        throw std::runtime_error("Incomplete timing data");
    }
    printf("%.1f FPS median %.3f p99 %.3f peak %.3f GPU ms (%u frames)\n", count / seconds, v.p50,
           v.p99, v.peak, v.samples);
    for (const auto &stage : stats.stages()) {
        printf("  %s %.4f", stage.name, stage.sum / count);
    }
    puts("");
    fflush(stdout);
}
} // namespace fly::research
