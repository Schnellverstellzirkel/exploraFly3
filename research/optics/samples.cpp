// Compile independently with c++ -std=c++20 -O3 samples.cpp -o samples.
// Goal: reduce edge coverage errors with short cyclic histories.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numeric>
#include <vector>

constexpr int n = 8;
using Permutation = std::array<int, n>;

struct Point {
    double x, y;
};

using Pattern = std::array<Point, n>;

struct Cost {
    double first;
    double distances[n][n];

    // Integrate distance to the origin over [0,x] x [0,y].
    static double rectangle(double x, double y) {
        if (x == 0 || y == 0) {
            return 0;
        }
        return (2 * x * y * std::hypot(x, y) + x * x * x * std::asinh(y / x) +
                y * y * y * std::asinh(x / y)) /
               6;
    }

    Cost(const Pattern &p) : first(0) {
        for (int i = 0; i < n; ++i) {
            for (double x : {p[i].x, 1 - p[i].x}) {
                for (double y : {p[i].y, 1 - p[i].y}) {
                    first += rectangle(x, y) / n;
                }
            }
            for (int j = 0; j < n; ++j) {
                distances[i][j] = std::hypot(p[i].x - p[j].x, p[i].y - p[j].y);
            }
        }
        // Half of the mean distance between two uniform samples in the square.
        first -= (2 + std::sqrt(2.) + 5 * std::asinh(1.)) / 30;
    }

    // Convolution of the periodic exponential weights with their reversal.
    static std::array<double, n> kernel(double a) {
        std::array<double, n> c{};
        for (int i = 0; i < n; ++i) {
            auto w = [a](int j) {
                return a == 0 ? 1. / n : a * std::pow(1 - a, j) / (1 - std::pow(1 - a, n));
            };
            for (int j = 0; j < n; ++j) {
                c[i] += w(j) * w((i + j) % n) / n;
            }
        }
        return c;
    }

    double score(const Permutation &order, const std::array<double, n> &c) const {
        double e = first;
        for (int i = 0; i < n; ++i) {
            for (int j = 0; j < i; ++j) {
                e -= c[i - j] * distances[order[i]][order[j]];
            }
        }
        return e * 2 / std::acos(-1.);
    }
};

int main() {
    Permutation natural{};
    std::iota(natural.begin(), natural.end(), 0);
    auto report = [&](const char *name, const Pattern &p) {
        Cost cost(p);
        printf("%18s", name);
        for (double alpha : {0., .125, .25}) {
            printf("   %.6f", std::sqrt(cost.score(natural, Cost::kernel(alpha))));
        }
        puts("");
    };
    puts("      edge RMSE       equal      0.125      0.250");
    auto halton = [](int v, int radix) {
        double x = 0, step = 1.;
        for (; v; v /= radix) {
            x += (v % radix) * (step /= radix);
        }
        return x;
    };
    Pattern h{};
    Point mean{};
    for (int i = 0; i < n; ++i) {
        h[i] = {halton(i + 1, 2), halton(i + 1, 3)};
        mean.x += h[i].x / n;
        mean.y += h[i].y / n;
    }
    report("Halton(2,3)", h);
    for (auto &p : h) {
        p.x += .5 - mean.x;
        p.y += .5 - mean.y;
    }
    report("centred Halton", h);
    auto pattern = [](const Permutation &ys) {
        Pattern p{};
        for (int i = 0; i < n; ++i) {
            p[i] = {(i + .5) / n, (ys[i] + .5) / n};
        }
        return p;
    };

    auto k = Cost::kernel(.25);
    std::vector<std::pair<double, Permutation>> sets;
    Permutation ys = natural;
    auto uniform = Cost::kernel(0);
    do {
        Cost c(pattern(ys));
        sets.emplace_back(c.score(natural, uniform), ys);
    } while (std::next_permutation(ys.begin(), ys.end()));
    std::sort(sets.begin(), sets.end());
    double best = 1;
    Pattern winner{};
    for (size_t i = 0; i < 128; ++i) {
        auto p = pattern(sets[i].second);
        Cost c(p);
        auto order = natural;
        do {
            double e = c.score(order, k);
            if (e < best) {
                best = e;
                for (int j = 0; j < n; ++j) {
                    winner[j] = p[order[j]];
                }
            }
        } while (std::next_permutation(order.begin() + 1, order.end()));
    }
    report("ordered 8-rooks", winner);
    puts("jitter x 16");
    for (auto p : winner) {
        printf(" {%2.0f,%2.0f}", 16 * p.x - 8, 16 * p.y - 8);
    }
    puts("");
}
