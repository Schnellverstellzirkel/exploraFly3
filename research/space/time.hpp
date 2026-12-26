#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <limits>
#include <linux/perf_event.h>
#include <sched.h>
#include <stdexcept>
#include <sys/syscall.h>
#include <unistd.h>
#include <vector>

namespace timing {
using std::size_t;
using std::uint64_t;

struct Counts {
    uint64_t n, enabled, running, cycles, instructions;
};

struct Events {
    int leader = -1, member = -1;

    Events() {
        perf_event_attr attr{};
        attr.size = sizeof(attr);
        attr.type = PERF_TYPE_HARDWARE;
        attr.exclude_kernel = attr.exclude_hv = 1;
        attr.read_format =
            PERF_FORMAT_GROUP | PERF_FORMAT_TOTAL_TIME_ENABLED | PERF_FORMAT_TOTAL_TIME_RUNNING;
        const auto open_event = [&](uint64_t event, int group) {
            attr.config = event;
            return int(syscall(SYS_perf_event_open, &attr, 0, -1, group, PERF_FLAG_FD_CLOEXEC));
        };
        leader = open_event(PERF_COUNT_HW_CPU_CYCLES, -1);
        if (leader >= 0) {
            member = open_event(PERF_COUNT_HW_INSTRUCTIONS, leader);
        }
        if (member < 0) {
            std::fprintf(stderr, "Hardware counters unavailable. Times still recorded.\n");
        }
    }

    ~Events() {
        if (member >= 0) {
            close(member);
        }
        if (leader >= 0) {
            close(leader);
        }
    }

    Counts get() const {
        Counts result{};
        if (member >= 0 &&
            (read(leader, &result, sizeof(result)) != sizeof(result) || result.n != 2)) {
            throw std::runtime_error("counter read");
        }
        return result;
    }
};

inline int64_t cpuTime() {
    timespec t{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t)) {
        throw std::runtime_error("thread clock");
    }
    return int64_t(t.tv_sec) * 1'000'000'000 + t.tv_nsec;
}

struct Sample {
    double cpu, wall, cycles, instructions;
};

template <class Fn> Sample measure(const Events &e, size_t count, size_t reps, Fn run) {
    using clock = std::chrono::steady_clock;
    const auto cpuStart = cpuTime();
    const auto start = clock::now();
    const auto before = e.get();
    for (size_t j = 0; j < reps; ++j) {
        run();
        asm volatile("" ::: "memory");
    }
    const auto after = e.get();
    const auto stop = clock::now();
    const double n = double(count * reps);
    const auto cpu = double(cpuTime() - cpuStart) / n;
    const auto wall = std::chrono::duration<double, std::nano>(stop - start).count() / n;
    const auto elapsed = after.enabled - before.enabled;
    const double denom = elapsed > 0 && elapsed == after.running - before.running
                             ? n
                             : std::numeric_limits<double>::quiet_NaN();
    return {cpu, wall, double(after.cycles - before.cycles) / denom,
            double(after.instructions - before.instructions) / denom};
}

struct Samples : std::vector<Sample> {
    template <class Fn> double quantile(Fn fn, size_t tenth = 5) const {
        std::vector<double> sorted;
        for (size_t j = 0; j < size(); ++j) {
            double x = fn(j);
            if (std::isfinite(x)) {
                sorted.push_back(x);
            }
        }
        if (sorted.empty()) {
            return std::numeric_limits<double>::quiet_NaN();
        }
        std::sort(sorted.begin(), sorted.end());
        return sorted[(sorted.size() - 1) * tenth / 10];
    }

    void print(const Samples &base) const {
        for (auto metric : {&Sample::cpu, &Sample::wall, &Sample::cycles, &Sample::instructions}) {
            std::printf(",%.5f", quantile([&](size_t j) { return (*this)[j].*metric; }));
        }
        for (size_t t : {1u, 5u, 9u}) {
            std::printf(",%.5f",
                        quantile([&](size_t j) { return base[j].cpu / (*this)[j].cpu; }, t));
        }
        size_t wins = 0;
        for (size_t j = 0; j < size(); ++j) {
            wins += (*this)[j].cpu < base[j].cpu;
        }
        std::printf(",%zu\n", wins);
    }
};
} // namespace timing
