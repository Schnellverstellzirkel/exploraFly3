// Occupancy proof by construction, plus boundary checks at production atlas
// sizes. Existing range tests can fail near an exact half-cell translation.
#include "shadow.hpp"
#include <cstdio>
using namespace fly;

int main() {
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
