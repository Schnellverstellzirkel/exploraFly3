#include "scan.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <limits>
#include <memory>
#include <random>
#include <string>
#include <vector>
#include <linux/perf_event.h>
#include <sched.h>
#include <sys/syscall.h>
#include <unistd.h>

// One pinned Linux thread. The two sources hold the very same sites and the
// output buffers are independent. Compare ordinary and streaming stores.
using namespace points;

namespace {
using std::size_t;
using std::uint64_t;
constexpr Point aligned_ref{100000, -200000, 12000};
constexpr Point arbitrary_ref{100000.123456789, -200000.11111111, 12000.056789};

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

int64_t cpu_time() {
    timespec t{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t)) {
        throw std::runtime_error("thread clock");
    }
    return int64_t(t.tv_sec) * 1'000'000'000 + t.tv_nsec;
}

template <class T> auto buffer(size_t n) {
    T *p = static_cast<T *>(std::aligned_alloc(64, 3 * n * sizeof(T)));
    if (!p) {
        throw std::bad_alloc();
    }
    return std::unique_ptr<T[], decltype(&std::free)>(p, &std::free);
}

struct Sample {
    double cpu, wall, cycles, instructions;
};

template <class Fn> Sample measure(const Events &e, size_t count, size_t reps, Fn run) {
    using clock = std::chrono::steady_clock;
    const auto cpu_start = cpu_time();
    const auto start = clock::now();
    const auto before = e.get();
    for (size_t j = 0; j < reps; ++j) {
        run();
        asm volatile("" ::: "memory");
    }
    const auto after = e.get();
    const auto stop = clock::now();
    const double n = double(count * reps);
    const auto cpu = double(cpu_time() - cpu_start) / n;
    const auto wall = std::chrono::duration<double, std::nano>(stop - start).count() / n;
    const auto elapsed = after.enabled - before.enabled;
    const double denom = elapsed > 0 && elapsed == after.running - before.running
                             ? n
                             : std::numeric_limits<double>::quiet_NaN();
    return {cpu, wall, double(after.cycles - before.cycles) / denom,
            double(after.instructions - before.instructions) / denom};
}

void generate(double *world, uint32_t *words, size_t n, bool grouped) {
    std::mt19937_64 rnd(0xe3f2);
    auto neighbor = [&]() { return int64_t(rnd() % 3) - 1; };
    auto jitter = [&]() { return double(rnd() >> 11) * 0x1p-46 - 64; };
    Point mid{};
    for (size_t i = 0; i < n; ++i) {
        layers::Address v{};
        if (grouped) {
            if (i % 256 == 0) {
                const auto block = layers::store(aligned_ref).block + neighbor() +
                                   layers::nx * (neighbor() + layers::ny * neighbor());
                const auto base = layers::block_origin(uint32_t(block));
                mid = layers::position(
                    layers::site({base.x + layers::xy_count / 2, base.y + layers::xy_count / 2,
                                  base.z + layers::z_count / 2}));
                mid = {std::round(mid.x), std::round(mid.y), std::round(mid.z)};
            }
            v = layers::store(mid + Point{jitter(), jitter(), jitter()});
        } else {
            v = {uint32_t(rnd() % (layers::nx * layers::ny * layers::nz)), uint32_t(rnd()),
                 uint32_t(rnd())};
        }
        const auto p = layers::restore(v);
        scan::put(words, n, i, v.block, v.lo, v.hi);
        scan::put(world, n, i, p.x, p.y, p.z);
    }
}

// Same vector math on both sides. The padded input has a 32-byte gap
// after every eight words. Each load then touches a separate cache line.
template <bool stream, size_t stride, class T>
[[gnu::noinline]] void control(const uint32_t *words, T *out, size_t count, Point ref) {
    scan::detail::general<stream, stride>(words, out, count / scan::width, ref);
    if constexpr (stream) {
        _mm_sfence();
    }
}

template <class T, class Source>
void run_case(const Events &e, const Source *world, const uint32_t *words, size_t n,
              const char *workload, Point reference, size_t passes, std::mt19937_64 &rnd) {
    auto a = buffer<T>(n), b = buffer<T>(n);
    const auto execute = [&](size_t k) {
        if constexpr (std::is_same_v<Source, double>) {
            switch (k) {
            case 0:
                scan::doubles<false>(world, a.get(), n, reference);
                break;
            case 1:
                scan::packed<false>(words, b.get(), n, reference);
                break;
            case 2:
                scan::doubles<true>(world, a.get(), n, reference);
                break;
            case 3:
                scan::packed<true>(words, b.get(), n, reference);
                break;
            default:
                throw std::runtime_error("invalid kernel");
            }
        } else {
            switch (k) {
            case 0:
                control<false, 2>(world, a.get(), n, reference);
                break;
            case 1:
                control<false, 1>(words, b.get(), n, reference);
                break;
            case 2:
                control<true, 2>(world, a.get(), n, reference);
                break;
            case 3:
                control<true, 1>(words, b.get(), n, reference);
                break;
            default:
                throw std::runtime_error("invalid kernel");
            }
        }
    };
    const size_t modes = n < 1048576 ? 1 : 2;
    for (size_t m = 0; m < modes; ++m) {
        execute(2 * m);
        execute(2 * m + 1);
        if (std::memcmp(a.get(), b.get(), 3 * n * sizeof(T))) {
            throw std::runtime_error("output mismatch");
        }
    }
    const size_t reps = std::max(size_t(1), (size_t{1} << 20) / n);
    std::array<std::vector<Sample>, 4> results;
    for (size_t i = 0; i < passes; ++i) {
        auto first = rnd() % modes;
        for (size_t k = 0; k < modes; ++k) {
            const auto m = (first + k) % modes;
            const auto order = rnd() % 2;
            for (size_t j = 0; j < 2; ++j) {
                const auto which = m * 2 + (order ^ j);
                // Prime the exact working set after switching between sources.
                execute(which);
                results[which].push_back(measure(e, n, reps, [&] { execute(which); }));
            }
        }
    }
    auto quantile = [&](auto value, size_t tenth = 5) {
        std::vector<double> sorted;
        for (size_t j = 0; j < passes; ++j) {
            double x = value(j);
            if (std::isfinite(x)) {
                sorted.push_back(x);
            }
        }
        if (sorted.empty()) {
            return std::numeric_limits<double>::quiet_NaN();
        }
        std::sort(sorted.begin(), sorted.end());
        return sorted[(sorted.size() - 1) * tenth / 10];
    };
    for (size_t m = 0; m < modes; ++m) {
        const auto &d = results[2 * m];
        const auto &p = results[2 * m + 1];
        std::printf("%s,%zu,%zu,%s,%zu", workload, n, sizeof(T) * 8, m ? "stream" : "normal",
                    passes);
        for (auto metric : {&Sample::cpu, &Sample::wall, &Sample::cycles, &Sample::instructions}) {
            for (const auto *values : {&d, &p}) {
                std::printf(",%.4f", quantile([&](size_t j) { return (*values)[j].*metric; }));
            }
        }
        for (size_t tenth : {1u, 5u, 9u}) {
            std::printf(",%.4f", quantile([&](size_t j) { return d[j].cpu / p[j].cpu; }, tenth));
        }
        size_t wins = 0;
        for (size_t i = 0; i < passes; ++i) {
            wins += p[i].cpu < d[i].cpu;
        }
        std::printf(",%zu\n", wins);
        std::fflush(stdout);
    }
}
} // namespace

int main(int argc, char **argv) {
    const auto passes = argc > 1 ? std::stoul(argv[1]) : 31;
    if (passes < 3 || passes > 1001) {
        throw std::invalid_argument("3 to 1001 passes");
    }
    std::mt19937_64 rnd(argc > 2 ? std::stoull(argv[2]) : 0xe3f3);
    const int cpu = sched_getcpu();
    std::fprintf(stderr, "%s, CPU %d, %zu passes\n", __VERSION__, cpu, passes);
    const Events e;
    std::puts("input,points,out_bits,stores,passes,base_cpu_ns,packed_cpu_ns,base_wall_ns,"
              "packed_wall_ns,base_cycles,packed_cycles,base_instr,packed_instr,speedup_p10,"
              "speedup_p50,speedup_p90,packed_wins");
    for (size_t n : {256u, 4096u, 65536u, 262144u, 524288u, 1048576u, 2097152u}) {
        auto world = buffer<double>(n);
        auto words = buffer<uint32_t>(n);
        for (bool grouped : {false, true}) {
            if (grouped && n != 4096 && n != 2097152) {
                continue;
            }
            generate(world.get(), words.get(), n, grouped);
            const auto test = [&](const char *name, Point ref) {
                run_case<float>(e, world.get(), words.get(), n, name, ref, passes, rnd);
                run_case<double>(e, world.get(), words.get(), n, name, ref, passes, rnd);
            };
            test(grouped ? "grouped" : "scattered", arbitrary_ref);
            if (grouped) {
                test("aligned", aligned_ref);
            }
        }
    }
    for (size_t n : {4096u, 2097152u}) {
        auto dense = buffer<uint32_t>(n);
        auto padded = buffer<uint32_t>(2 * n);
        auto world = buffer<double>(n);
        generate(world.get(), dense.get(), n, false);
        for (size_t i = 0; i < 3 * n; i += 8) {
            std::copy_n(dense.get() + i, 8, padded.get() + 2 * i);
            std::fill_n(padded.get() + 2 * i + 8, 8, 0u);
        }
        run_case<float>(e, padded.get(), dense.get(), n, "padding", arbitrary_ref, passes, rnd);
        run_case<double>(e, padded.get(), dense.get(), n, "padding", arbitrary_ref, passes, rnd);
    }
    if (cpu != sched_getcpu()) {
        std::fprintf(stderr, "CPU changed. Pin with taskset for measurements.\n");
    }
}
