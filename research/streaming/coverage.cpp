// Occupancy proof by construction, plus boundary checks at production atlas
// sizes. The old floating range test could fail at half-cell translations.
#include "shadow.hpp"
#include <array>
#include <bitset>
#include <cstdio>
using namespace fly;

namespace {
// A numeric maximum can hide a missing contributor. Carry sets of source
// lanes instead to check every possible exclusive prefix and the block carry.
bool prefixSources() {
    using Sources = std::bitset<128>;
    std::array<Sources, 128> prefixes{};
    for (size_t i = 0; i < prefixes.size(); ++i) {
        prefixes[i].set(i);
    }
    for (size_t step = 1; step < 64; step *= 4) {
        auto prior = prefixes;
        for (size_t i = 0; i < prefixes.size(); ++i) {
            for (size_t offset = step; offset <= 3 * step && offset <= i; offset += step) {
                prefixes[i] |= prior[i - offset];
            }
        }
    }
    Sources expected;
    for (size_t i = 0; i < prefixes.size(); ++i) {
        auto exclusive = i ? prefixes[i - 1] : Sources{};
        if (i > 64) {
            exclusive |= prefixes[i - 65];
        }
        if (exclusive != expected) {
            return false;
        }
        expected.set(i);
    }
    return (prefixes[63] | prefixes[127]) == expected;
}
} // namespace

int main() {
    if (!prefixSources()) {
        std::fputs("Incorrect radix-4 prefix or carry\n", stderr);
        return 1;
    }
    std::puts("Radix-4 source sets verified for 128 lanes and block carry");
    int holes = 0, overlaps = 0, failures = 0;
    for (int rows : {4096, 8192, 12288, 16384}) {
        for (int cols : {4096, 8192, 12288, 16384}) {
            for (float az : {0.f, 1.f, 23.5f, 33.f, 42.f, 45.f, 61.f, 93.f, 135.f, 150.f, 224.f,
                             245.f, 294.f, 330.f, 359.f}) {
                VkExtent2D dims{unsigned(cols), unsigned(rows)};
                auto sweep = Sweep::forSun(dims, orientation(rad(az), rad(10.)).forward);
                auto ax = sweep.axis;
                int m = ax.x ? rows : cols, n = ax.x ? cols : rows;
                int start = -int(sweep.slopes.z), end = start + sweep.lineCount(dims);
                for (int i = 0; i < m; i++) {
                    float c = ax.z * i;
                    int first = -int(std::floor(c + .5f));
                    if (first < start || first + n > end) {
                        ++failures;
                    }
                    for (int j = first - 1; j <= first; j++) {
                        int coverage = 0;
                        for (int row : {j, j + n, j - n}) {
                            float b = row + c;
                            coverage += row >= start && row < end && b >= -.5f && b < n - .5f;
                        }
                        if (coverage == 0) {
                            if (!holes) {
                                printf("First missing row %d · atlas %dx%d · heading %g · i=%d · "
                                       "shear=%.9g\n",
                                       j, cols, rows, az, i, ax.z);
                            }
                            holes++;
                        } else if (coverage > 1) {
                            ++overlaps;
                        }
                    }
                }
            }
        }
    }
    printf("Legacy holes %d overlaps %d · integer-window escapes %d\n", holes, overlaps, failures);
    return holes > 0 && !failures ? 0 : 1;
}
