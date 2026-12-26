#include "frames.hpp"
#include "telemetry.hpp"
#include "stream.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace {
using namespace fly;
using Clock = std::chrono::steady_clock;
constexpr auto n = Telemetry::window;
using trace_test::batch;
using trace_test::batches;
trace_test::Samples input;
Times normal, extra;

void prepare() {
    trace_test::fill(input);
    // Exercise realistic changes of label positions. Durations are synthetic.
    auto append = [](Times &r, const char *name, double ms) {
        r.names[r.count] = name;
        r.ms[r.count++] = ms;
        r.total += ms;
    };
    append(extra, "shadow", .309);
    append(extra, "cloudlight", .258);
    for (auto *r : {&normal, &extra}) {
        append(*r, "hull shadow", .067);
        append(*r, "sky", .031);
        append(*r, "mist", .125);
        append(*r, "waves", .204);
        append(*r, "mirror", .467);
        append(*r, "depth", .058);
        append(*r, "land", .530);
        append(*r, "Wyvern", .123);
        append(*r, "resolve", .276);
        append(*r, "release", .002);
    }
}

double signature(double median, double p99, double p999, double peak) {
    return median + p99 + p999 + peak;
}

// Favor the baseline by omitting mean, budget, spikes, recent rate and graph.
struct Naive {
    std::array<float, n> ring{};
    uint32_t head{};

    void push(double value) {
        ring[head] = float(value);
        head = (head + 1) % n;
    }

    double read() const {
        auto copy = ring;
        std::sort(copy.begin(), copy.end());
        return signature(.5 * (double(copy[n / 2 - 1]) + copy[n / 2]), copy[n - n / 100 - 1],
                         copy[n - n / 1000 - 1], copy[n - 1]);
    }
};

struct Live {
    Telemetry perf;

    void push(double value) { perf.push(value); }

    double read() const {
        auto s = perf.stats();
        return signature(s.p50, s.p99, s.p999, s.peak);
    }
};

uint64_t threadTime() {
    timespec stamp{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &stamp);
    return uint64_t(stamp.tv_sec) * 1'000'000'000 + stamp.tv_nsec;
}

void report(const char *label, std::span<double> ns, double sum, std::span<double> cpu = {}) {
    std::sort(ns.begin(), ns.end());
    auto q = [&](size_t percent) { return ns[(ns.size() * percent + 99) / 100 - 1]; };
    std::printf("%-26s %9.1f %9.1f %9.1f %10.1f", label, q(50), q(95), q(99), ns.back());
    if (!cpu.empty()) {
        std::sort(cpu.begin(), cpu.end());
        ns = cpu;
        std::printf(" %9.1f %9.1f", q(50), q(99));
    } else {
        std::printf(" %9s %9s", "-", "-");
    }
    std::printf(" %15.4f\n", sum);
}

template <typename State = Live, typename Step>
double measure(const char *label, Step one, uint32_t perBatch = batch) {
    State state;
    for (uint32_t i = 0; i < n; ++i) {
        state.push(input[i]);
    }
    double sum = state.read();
    std::array<double, batches> times{}, cpu{};
    uint32_t i = n;
    for (uint32_t j = 0; j < batches; ++j) {
        auto before = threadTime();
        auto start = Clock::now();
        for (auto stop = i + perBatch; i < stop; ++i) {
            sum += one(state, i);
        }
        times[j] =
            std::chrono::duration<double, std::nano>(Clock::now() - start).count() / perBatch;
        cpu[j] = double(threadTime() - before) / perBatch;
    }
    sum += state.read();
    report(label, times, sum, cpu);
    return sum;
}

template <typename Step> void displaced(const char *label, Step one) {
    Live state;
    for (uint32_t i = 0; i < n; ++i) {
        state.push(input[i]);
    }
    double sum = state.read();
    static volatile uint64_t scratch[256 * 1024 / sizeof(uint64_t)]{};
    std::array<double, 1024> times{};
    uint32_t i = n;
    for (auto &t : times) {
        // Displace L1 between single samples, outside the timed interval.
        for (uint32_t j = 0; j < std::size(scratch); j += 8) {
            scratch[j] = i;
        }
        auto start = Clock::now();
        sum += one(state, i++);
        t = std::chrono::duration<double, std::nano>(Clock::now() - start).count();
    }
    sum += state.read();
    report(label, times, sum);
}
} // namespace

int main() {
    prepare();
    std::printf("%u frames, %zu bytes per Telemetry, %u batches of %u unless noted\n", n,
                sizeof(Telemetry), batches, batch);
    std::puts("ns / interval               wall p50       p95       p99        max   CPU p50       "
              "p99        checksum");
    auto update = [](auto &s, auto i) {
        s.push(input[i]);
        return 0.;
    };
    auto stats = [&](auto &s, auto i) {
        update(s, i);
        return s.read();
    };
    auto all = [](Live &s, auto i, uint32_t interval = 11) {
        s.perf.push(input[i], (i % interval) ? &normal : &extra);
        return s.read() + s.perf.fps() + s.perf.history().back() + s.perf.gpu().mean();
    };
    measure("timer control", [](auto &, auto) { return 0.; });
    measure("push", update);
    measure("push + graph & FPS", [](Live &s, auto i) {
        s.push(input[i]);
        return s.perf.fps() + s.perf.history().back();
    });
    measure("push + stats", stats);
    measure("push + stable stages", [](Live &s, auto i) {
        s.perf.push(input[i], &normal);
        return s.perf.gpu().mean();
    });
    measure("all + variable stages", all);
    measure("all + alternating stages", [&](Live &s, auto i) { return all(s, i, 2); });
    auto reference = measure<Naive>("copy + sort (4 per batch)", stats, 4);
    auto measured = measure("push + stats (4 per batch)", stats, 4);
    if (reference != measured) {
        std::fputs("mismatched quantiles\n", stderr);
        return 1;
    }
    displaced("1x displaced timer", [](auto &, auto) { return 0.; });
    displaced("1x displaced push", update);
    displaced("1x displaced all", all);
}
