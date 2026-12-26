#include "write.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <numeric>
#include <random>
#include <vector>

// Start with existing double positions. Compare k reads with one batch encode
// followed by k reads. Both scans return double offsets and change the reference.
using namespace points;

namespace {
using std::size_t;

int64_t cpu() {
    timespec t{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t)) {
        throw std::runtime_error("clock");
    }
    return t.tv_sec * int64_t{1000000000} + t.tv_nsec;
}

template <class T> auto buffer(size_t n) {
    T *p = static_cast<T *>(std::aligned_alloc(64, 3 * n * sizeof(T)));
    if (!p) {
        throw std::bad_alloc();
    }
    return std::unique_ptr<T[], decltype(&std::free)>(p, &std::free);
}

[[gnu::noinline]] void scalar(const double *__restrict__ in, uint32_t *__restrict__ out, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        const auto p = layers::store(scan::get(in, n, i));
        scan::put(out, n, i, p.block, p.lo, p.hi);
    }
}

template <bool stream> void measure(size_t n) {
    auto src = buffer<double>(n), out = buffer<double>(n);
    auto packed = buffer<uint32_t>(n);
    std::mt19937_64 rnd(0x4141);
    auto u = [&]() { return double(rnd() >> 11) * 0x1p-52 - 1; };
    for (size_t i = 0; i < n; ++i) {
        auto x = u() * limit.x, y = u() * limit.y, z = u() * limit.z;
        scan::put(src.get(), n, i, x, y, z);
    }
    const size_t reps = std::max(size_t(1), 131072 / n);
    constexpr size_t passes = 15;
    for (int k : {0, 1, 2, 4, 8, 16}) {
        auto run = [&](bool compact) {
            if (k == 0 && !compact) {
                scalar(src.get(), packed.get(), n);
            }
            if (compact) {
                writing::encode(src.get(), packed.get(), n);
            }
            for (int j = 0; j < k; ++j) {
                Point ref{110003.05 + j, -151233.25 + j * .2, 327.5 + j * .33};
                if (compact) {
                    scan::packed<stream>(packed.get(), out.get(), n, ref);
                } else {
                    scan::doubles<stream>(src.get(), out.get(), n, ref);
                }
                asm volatile("" ::: "memory");
            }
            asm volatile("" ::: "memory");
        };
        std::array<double, passes> baseline{}, candidate{}, ratios{};
        run(false);
        run(true);
        for (size_t i = 0; i < passes; ++i) {
            bool first = rnd() % 2 != 0;
            for (bool m : {first, !first}) {
                const auto t = cpu();
                for (size_t r = 0; r < reps; ++r) {
                    run(m);
                }
                (m ? candidate : baseline)[i] = double(cpu() - t) / double(n * reps);
            }
            ratios[i] = baseline[i] / candidate[i];
        }
        auto median = [](auto t) {
            std::sort(t.begin(), t.end());
            return t[passes / 2];
        };
        std::printf("%zu,%d,%.4f,%.4f,%.4f\n", n, k, median(baseline), median(candidate),
                    median(ratios));
        std::fflush(stdout);
    }
}
} // namespace

int main() {
    std::puts("points,scans,baseline_ns,packed_ns,speedup");
    measure<false>(4096);
    measure<true>(2097152);
}
