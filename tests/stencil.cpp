#include "stencil.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>

int main() {
    using namespace fly::wyvern;
    Lettering type;
    auto start = std::chrono::steady_clock::now();
    Stencil sheet(type);
    auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start);
    std::array<double, 14> original{};
    size_t off = 0;
    double drift = 0., relative = 0.;
    for (int level = 0; level < sheet.levels; ++level) {
        int n = sheet.width >> level;
        std::array<double, 14> sum{};
        for (int y = 0; y < n; ++y) {
            for (int x = 0; x < n; ++x) {
                auto p = sheet.atlas.at(off + n * y + x);
                bool edgeX = x == 0 || x == n - 1;
                bool edgeY = y == 0 || y == n - 1;
                if (p.red + p.white > 255 || ((edgeX || edgeY) && (p.red || p.white))) {
                    return 1;
                }
                sum[0] += p.red;
                sum[1] += p.white;
                if (level > 5) {
                    continue;
                }
                int row = y / (n / 4);
                bool split = x == n / 2 || x == n / 2 - 1;
                bool guard = y % (n / 4) == 0 || y % (n / 4) == n / 4 - 1;
                if (((edgeX || guard) && (p.blue || p.alpha)) ||
                    (split && ((row >= 1 && p.alpha) || (row == 3 && p.blue)))) {
                    return 2;
                }
                sum[2 + row + int(row == 3 && x >= n / 2)] += p.blue;
                sum[7 + row + (row >= 1 ? row - 1 + int(x >= n / 2) : 0)] += p.alpha;
            }
        }
        for (int i = 0; i < (level <= 5 ? int(sum.size()) : 2); ++i) {
            double area = sum[i] / (255. * n * n);
            if (level == 0) {
                if (area < .0015) {
                    return 3;
                }
                original[i] = area;
            }
            drift = std::max(drift, std::abs(area - original[i]));
            relative = std::max(relative, std::abs(area - original[i]) / original[i]);
        }
        off += n * n;
    }
    if (sheet.atlas.size() != off) {
        return 4;
    }
    // Measure the connected filled triangle independently of exterior
    // lettering by following the run through the centre in each row.
    int n = sheet.width;
    auto ink = [&](int x, int y) {
        auto p = sheet.atlas.at(y * n + x);
        return p.red + p.white;
    };
    double triangle = 0.;
    std::array<int, 3> danger{};
    bool done = false;
    for (int y = 0; y < n; ++y) {
        int left = n / 2, right = left;
        if (!done && ink(left, y)) {
            while (ink(left - 1, y)) {
                --left;
            }
            while (ink(right, y)) {
                ++right;
            }
        } else if (triangle > 0) {
            done = true;
        }
        for (int x = 0; x < n; ++x) {
            if (x >= left && x < right) {
                triangle += ink(x, y);
            } else {
                danger[done ? 2 : int(x >= n / 2)] += ink(x, y);
            }
        }
    }
    for (auto paint : danger) {
        if (paint < 255 * 600) {
            return 6;
        }
    }
    double inches = .320 / .0254 * std::sqrt(4. * triangle / (255. * n * n * std::sqrt(3.)));
    printf("Service stencils · %zu bytes · %.3f ms generation · triangle %.5f in · "
           "max coverage drift %.6f (%.3f%% relative)\n",
           off * sizeof(Stencil::Ink), ms.count(), inches, drift, 100. * relative);
    return std::abs(inches - 9.) <= .001 && drift < .0005 && relative < .01 ? 0 : 5;
}
