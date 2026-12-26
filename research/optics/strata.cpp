// Select a 64 by 32 stratified meter with one sample per row and column
// of a 2048 by 2048 fine grid. Minimize exact projected edge discrepancy.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <tuple>
#include <vector>

constexpr int nx = 64, ny = 32, n = nx * ny;
constexpr double pi = 3.14159265358979323846;

// Integral of hypot(x,y) on a rectangle anchored at the origin.
double mass(double x, double y) {
    return (2 * x * y * std::hypot(x, y) + x * x * x * std::asinh(y / x) +
            y * y * y * std::asinh(x / y)) /
           6;
}

// Integral with a triangular weight (a−x)(b−y) from independent point pairs.
double meanDistance(double a, double b) {
    auto xMoment = [](double x, double y) {
        return (y * (2 * y * y + 5 * x * x) * std::hypot(x, y) +
                3 * x * x * x * x * std::asinh(y / x) - 2 * y * y * y * y) /
               24;
    };
    double both = (std::pow(std::hypot(a, b), 5.) - std::pow(a, 5.) - std::pow(b, 5.)) / 15;
    return 4 * (a * b * mass(a, b) - b * xMoment(a, b) - a * xMoment(b, a) + both) /
           (a * a * b * b);
}

// Given a cell displacement, the possible displacement of samples within
// their cells has exactly two values. Count their multiplicities separately.
struct Shift {
    int shift, count;
};

template <int size> auto displacements(int k) {
    std::array<std::array<Shift, 2>, size * 2 - 1> result{};
    for (int d = 1 - size; d < size; d++) {
        int base = (k * d) & (size - 1);
        auto &pair = result[d + size - 1];
        pair[0].shift = base;
        pair[1].shift = base - size;
        for (int start = std::max(0, -d); start < std::min(size, size - d); ++start) {
            int delta = (k * (start + d)) % size - (k * start) % size;
            ++pair[delta != base].count;
        }
    }
    return result;
}

double score(int p, int q, double aspect) {
    auto u = displacements<ny>(p);
    auto v = displacements<nx>(q);
    double a = std::sqrt(aspect), b = 1. / a;
    double fromUniform = 0, pairSum = 0;
    for (int x = 0; x < nx; ++x) {
        for (int y = 0; y < ny; ++y) {
            double px = (x * ny + (p ? (p * y) % ny + .5 : ny / 2.)) / n * a;
            double py = (y * nx + (q ? (q * x) % nx + .5 : nx / 2.)) / n * b;
            for (double dx : {px, a - px}) {
                for (double dy : {py, b - py}) {
                    fromUniform += mass(dx, dy);
                }
            }
        }
    }
    for (int x = 1 - nx; x < nx; ++x) {
        for (int y = 1 - ny; y < ny; ++y) {
            for (auto [dx, cx] : u[y + ny - 1]) {
                for (auto [dy, cy] : v[x + nx - 1]) {
                    double xx = (x * ny + dx) * a, yy = (y * nx + dy) * b;
                    pairSum += (cx * cy) * std::sqrt(xx * xx + yy * yy);
                }
            }
        }
    }
    double excess = fromUniform / n - .5 * pairSum / n / n / n - .5 * meanDistance(a, b);
    return 2 * excess / pi;
}

int main() {
    if (std::abs(meanDistance(1, 1) - (2 + std::sqrt(2.) + 5 * std::asinh(1.)) / 15.) > 1e-12) {
        return 2;
    }
    std::vector<std::tuple<double, int, int>> candidates;
    for (int p = 1; p < ny; p += 2) {
        for (int q = 1; q < nx; q += 2) {
            candidates.emplace_back(score(p, q, 16. / 9.), p, q);
        }
    }
    std::sort(candidates.begin(), candidates.end());
    auto report = [](int p, int q) {
        printf("%2d %2d", p, q);
        for (double ratio : {16. / 9., 21. / 9., 4. / 3., 9. / 16.}) {
            printf("  %.9f", std::sqrt(score(p, q, ratio)));
        }
        puts("");
    };
    puts(" p  q     16/9         21/9          4/3          9/16");
    report(0, 0);
    report(21, 39);
    for (int i = 0; i < 8; i++) {
        auto [energy, p, q] = candidates[i];
        report(p, q);
    }
}
