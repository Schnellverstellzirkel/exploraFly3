// Compare the cost of loading two terrain assets with the production decoder.
#include "heights.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <stdexcept>

namespace {
constexpr int repeats = 20;
using Times = std::array<double, repeats>;

void report(const char *label, Times t) {
    std::sort(t.begin(), t.end());
    std::printf("  %s ms median %.2f p95 %.2f max %.2f\n", label,
                (t[repeats / 2 - 1] + t[repeats / 2]) * .5, t[18], t.back());
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 3) {
        throw std::runtime_error("Expected old.efh new.efh");
    }
    Times wall[2], cpu[2];
    using Clock = std::chrono::steady_clock;
    for (int i = -2; i < repeats; ++i) {
        for (int k = 0; k < 2; ++k) {
            int j = k ^ (i & 1);
            auto start = Clock::now();
            auto c = std::clock();
            auto field = fly::loadHeights(argv[j + 1]);
            if (i >= 0) {
                cpu[j][i] = (std::clock() - c) * (1000. / CLOCKS_PER_SEC);
                wall[j][i] =
                    std::chrono::duration<double, std::milli>(Clock::now() - start).count();
            }
            if (field.size() != fly::gridArea) {
                throw std::runtime_error("Wrong terrain size");
            }
        }
    }
    for (int j = 0; j < 2; j++) {
        std::puts(argv[j + 1]);
        report("CPU", cpu[j]);
        report("wall", wall[j]);
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
