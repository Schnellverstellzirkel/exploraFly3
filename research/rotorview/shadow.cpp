// Minimize the integrated error of shutter intervals under the actual
// single-gather aircraftSun and four-gather planeShade kernels. No measured image enters the
// search.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace {
constexpr int N = 6;
using Filter = std::array<double, (2 * N + 1) * (2 * N + 1)>;

constexpr int at(int x, int y) {
    return (x + N) + (y + N) * (2 * N + 1);
}

Filter kernel(double penumbra) {
    constexpr int samples = 64;
    Filter result{};
    for (int y = 0; y < samples; y++) {
        for (int x = 0; x < samples; x++) {
            Filter image{};
            auto tap = [&](double u, double v) {
                double px = (x + .5) / samples + penumbra * u;
                double py = (y + .5) / samples + penumbra * v;
                int i = int(floor(px)), j = int(floor(py));
                double a = px - i, b = py - j;
                image[at(i, j)] += .25 * (1. - a) * (1. - b);
                image[at(i + 1, j)] += .25 * a * (1. - b);
                image[at(i, j + 1)] += .25 * (1. - a) * b;
                image[at(i + 1, j + 1)] += .25 * a * b;
            };
            tap(1., .29);
            tap(-1., -.29);
            tap(-.29, 1.);
            tap(.29, -1.);
            for (int i = -2; i <= 3; i++) {
                for (int j = -2; j <= 3; j++) {
                    if (!image[at(i, j)]) {
                        continue;
                    }
                    for (int k = -2; k <= 3; k++) {
                        for (int l = -2; l <= 3; l++) {
                            result[at(k - i, l - j)] +=
                                image[at(i, j)] * image[at(k, l)] / (samples * samples);
                        }
                    }
                }
            }
        }
    }
    return result;
}

// A continuous square, reconstructed by bilinearly interpolating the four
// neighbouring odd-width boxes. Integrate the autocorrelation separably.
Filter square(int width) {
    std::array<double, 2 * N + 1> row{};
    for (int i = 0; i < width; i++) {
        for (int j = 0; j < width; j++) {
            double weight = 1. / (6. * width * width);
            row[N + i - j] += 4. * weight;
            row[N + i - j - 1] += weight;
            row[N + i - j + 1] += weight;
        }
    }
    Filter result{};
    for (int i = -N; i <= N; i++) {
        for (int j = -N; j <= N; j++) {
            result[at(i, j)] = row[N + i] * row[N + j];
        }
    }
    return result;
}

// Joint probability for an interval with uniform start and length on the
// circle, minus the mean squared length. The resulting kernel is B2(d).
double covariance(double d) {
    d -= std::floor(d);
    return 1. / 6. - d * (1. - d);
}

template <typename Phase> double cost(const Filter &f, Phase phase, int side = 1) {
    double sum = 0.;
    for (int i = -N; i <= N; i++) {
        for (int j = -N; j <= N; j++) {
            if (f[at(i, j)] == 0) {
                continue;
            }
            for (int x = 0; x < side; x++) {
                for (int y = 0; y < side; y++) {
                    sum += f[at(i, j)] * covariance(phase(x + i, y + j) - phase(x, y));
                }
            }
        }
    }
    return sqrt(sum) / (side);
}
} // namespace

int main() {
    auto core = kernel(0.), first = kernel(.57), mid = kernel(1.), last = kernel(1.6);
    Filter mixture;
    for (size_t i = 0; i < mixture.size(); ++i) {
        mixture[i] = .85 * core[i] + .1 * first[i] + .025 * (mid[i] + last[i]);
    }
    auto bayer = [](int x, int y) {
        const int order[] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
        return (order[(x & 3) + 4 * (y & 3)] + .5) / 16.;
    };
    constexpr int period = 257;
    auto sequence = [](int u, int v) {
        return [=](int x, int y) { return (u * x + v * y + .5) / period; };
    };
    auto wide = square(3), longer = square(5);
    auto solve = [&](const Filter &target) {
        int a = 0, b = 0;
        double best = 1;
        for (int i = 1; i <= period / 2; ++i) {
            for (int j = 1; j <= period / 2; ++j) {
                double e = cost(target, sequence(i, j));
                if (e < best) {
                    best = e;
                    a = i;
                    b = j;
                }
            }
        }
        printf("PCF adapted (%d,%d) / %d, weighted RMS %.6f\n", a, b, period, best);
        for (auto &k : {core, first, mid, last, wide, longer}) {
            printf("4x4 Bayer %.6f, adapted %.6f\n", cost(k, bayer, 4), cost(k, sequence(a, b)));
        }
    };
    solve(mixture);
    solve(wide);
    solve(longer);
    for (size_t i = 0; i < mixture.size(); ++i) {
        mixture[i] = .06 * mixture[i] + .7 * wide[i] + .24 * longer[i];
    }
    solve(mixture);
}
