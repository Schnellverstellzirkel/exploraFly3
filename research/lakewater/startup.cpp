#include "wateroptics.hpp"
#include "wavebalance.hpp"
#include <chrono>
#include <cstdio>

namespace {
using namespace fly::water;
using Clock = std::chrono::steady_clock;
constexpr int repeats = 64;

struct Timing {
    std::array<double, repeats> elapsed;

    template <typename F> void measure(int i, F &&build) {
        auto start = Clock::now();
        build();
        auto end = Clock::now();
        if (i >= 0) {
            elapsed[i] = std::chrono::duration<double, std::milli>(end - start).count();
        }
    }

    void report(const char *item, size_t bytes) {
        std::sort(elapsed.begin(), elapsed.end());
        std::printf("%-13s %7zu bytes, p50 %.4f, p95 %.4f ms\n", item, bytes, elapsed[repeats / 2],
                    elapsed[repeats * 95 / 100]);
    }
};
} // namespace

int main() {
    Timing a, b, c;
    Spectrum source;
    WaveBalance lookup;
    OpticsTable table;
    for (int i = -4; i < repeats; i++) {
        a.measure(i, [&] { source.build({}); });
        b.measure(i, [&] { lookup.build({}); });
        c.measure(i, [&] { table.build(); });
    }
    a.report("FFT seed", source.modes.size() * sizeof(fly::F4));
    b.report("Wave gains", sizeof(lookup));
    c.report("Optical table", sizeof(table));
}
