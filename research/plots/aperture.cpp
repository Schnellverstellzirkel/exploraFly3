#include "sampling.hpp"
#include <cstdio>
#include <random>
#include <stdexcept>
#include <string>

// Numerical integration over projected pixel rectangles. Each 2 m area
// sample has a piecewise-constant footprint. Vary orientation and incidence
// over both farm charts. No camera pose or source photograph is used.
using namespace farm::reference;

namespace {
struct Integral {
    double coverage, green;
};

struct Error {
    double square{}, change{}, green{};
    int n{};

    void add(double alpha, double delta, double g) {
        square += alpha * alpha;
        change += delta * delta;
        green += g * g;
        ++n;
    }

    void merge(const Error &other) {
        square += other.square;
        change += other.change;
        green += other.green;
        n += other.n;
    }

    void print() const {
        printf(" %.6f/%.6f/%.7f", std::sqrt(square / n), std::sqrt(change / n),
               std::sqrt(green / n));
    }
};

Integral box(const Atlas &atlas, double x, double y, double dx, double dy, double ratio, int n) {
    int a = 0, g = 0;
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            double s = (i + .5) / n - .5, t = ((j + .5) / n - .5) / ratio;
            double u = x + s * dx - t * dy, v = y + s * dy + t * dx;
            auto sample = at(atlas, int(u / pitch), int(v / pitch), 0);
            a += sample[3];
            g += sample[1];
        }
    }
    return {a / (n * n * 255.), g * reflectanceRange / (n * n * 255.)};
}
} // namespace

int main(int argc, char **argv) try {
    int grid = argc > 2 ? std::stoi(argv[2]) : 16;
    if (grid < 8 || grid > 64 || argc > 3) {
        throw std::invalid_argument("usage: plots-aperture [ATLAS [8..64]]");
    }
    auto atlas = read(argc > 1 ? argv[1] : "assets/olden.plots.v2.zst");
    std::mt19937 rng(9442);
    auto random = [&]() { return std::ldexp(double(rng()), -32); };
    constexpr std::array<double, 4> scales{0., .5, .45, .55};
    std::array<Error, scales.size()> totals{};
    printf("%d × %d integration, RMS area / quarter-pixel change / premultiplied green, "
           "scales (0 = geometric mean)",
           grid, grid);
    for (double f : scales) {
        printf(" %.4f", f);
    }
    printf("\n");
    for (double ratio : {1., 1.5, 2., 3., 4., 1. / .18}) {
        std::array<Error, scales.size()> errors{};
        for (int i = 0; i < 16384; ++i) {
            double footprint = std::exp2(1. + 3. * random()), angle = 6.28318530718 * random();
            auto chart = charts[random() < .15 ? 0 : 1];
            double x = pitch * (chart.x + random() * chart.w);
            double y = pitch * (chart.y + random() * chart.h);
            double dx = std::cos(angle) * footprint * std::sqrt(ratio);
            double dy = std::sin(angle) * footprint * std::sqrt(ratio);
            double stepX = (i % 2 ? .25 * dx : -.25 * dy / ratio);
            double stepY = (i % 2 ? .25 * dy : .25 * dx / ratio);
            auto first = box(*atlas, x, y, dx, dy, ratio, grid);
            auto second = box(*atlas, x + stepX, y + stepY, dx, dy, ratio, grid);
            for (size_t k = 0; k < scales.size(); k++) {
                double scale = k == 0 ? 1. : 2. * scales[k] * projectedScale(1. / ratio);
                auto a = sample(*atlas, x, y, footprint, scale);
                auto b = sample(*atlas, x + stepX, y + stepY, footprint, scale);
                errors[k].add(a[3] - first.coverage,
                              b[3] - a[3] - (second.coverage - first.coverage), a[1] - first.green);
            }
        }
        printf("Ratio %.3f", ratio);
        for (size_t k = 0; k < errors.size(); k++) {
            errors[k].print();
            totals[k].merge(errors[k]);
        }
        printf("\n");
    }
    printf("Combined ");
    for (const auto &item : totals) {
        item.print();
    }
    printf("\n");
    if (totals[1].square >= totals[0].square || totals[1].change >= totals[0].change) {
        return 1;
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
