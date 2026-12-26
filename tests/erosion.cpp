#include "erosion.hpp"
#include "lakes.hpp"
#include <chrono>
#include <cstdio>
#include <ctime>
#include <stdexcept>
#include <string_view>

namespace {
using namespace fly;
using fly::erosion::detail::Cell;
using fly::erosion::detail::Jet;

void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

struct Random {
    uint32_t state = 1337;

    double operator()() {
        state = state * 1664525u + 1013904223u;
        return state * (1. / 4294967296.);
    }
};

Jet point(const Cell &c, double x, double y) {
    return c.sample(Jet{x, 1, 0}, Jet{y, 0, 1});
}

void verify() {
    Random rnd;
    int crossed = 0, protectedCells = 0, edges = 0;
    double maxGrad = 0, maxGap = 0, maxHeight = 0, maxEdgeSlope = 0;
    constexpr int n = 20000;
    for (int it = 0; it < n; it++) {
        int i = int(rnd() * 16380) + 1, j = int(rnd() * 16380) + 1;
        double z[5][5];
        int mode = it % 6;
        for (int y = 0; y < 5; y++) {
            for (int x = 0; x < 5; x++) {
                switch (mode) {
                case 0:
                    z[y][x] = 945.5;
                    break;
                case 1:
                    z[y][x] = 800. + x * 14.25 - y * 23.75;
                    break;
                case 2:
                    z[y][x] = int(140 * rnd() - 70) / 16.;
                    break;
                case 3:
                    z[y][x] = 800. + int(40 * rnd() - 20) / 16.;
                    break;
                default:
                    z[y][x] = 800. + std::round(720 * rnd() - 360) / 16.;
                    break;
                }
            }
        }
        auto read = [&](int a, int b) { return z[b - j + 1][a - i + 1]; };
        double water = mode == 3 ? 800. : 0.;
        Cell c(i, j, read, water);
        for (int k = 0; k < 4; k++) {
            double h = c.sample(double(k & 1), double(k >> 1));
            require(h == c.h[k], "Moved survey vertex");
        }
        auto [lo, hi] = std::minmax_element(c.h.begin(), c.h.end());
        for (int k = 0; k < 8; k++) {
            double x = .0001 + .9998 * rnd(), y = .0001 + .9998 * rnd();
            auto r = point(c, x, y);
            double b = erosion::detail::bilinear(c.h, x, y);
            require(std::isfinite(r.h) && std::isfinite(r.x) && std::isfinite(r.y),
                    "Non-finite query");
            require(r.h >= *lo - 1e-10 && r.h <= *hi + 1e-10, "Violated patch bounds");
            if (mode <= 1) {
                require(std::abs(r.h - b) < 1e-10, "Bent an affine plane");
            }
            if (*lo <= water + 3. / 16. && *hi >= water - 3. / 16.) {
                require(r.h == b, "Disturbed a protected shoreline");
                crossed++;
            }
            if (c.protectedMask == 15) {
                protectedCells++;
            }
            constexpr double h = 2e-6;
            double dx = (c.sample(x + h, y) - c.sample(x - h, y)) / (2 * h);
            double dy = (c.sample(x, y + h) - c.sample(x, y - h)) / (2 * h);
            maxGrad = std::max(maxGrad, std::hypot(dx - r.x, dy - r.y));
        }
        for (int axis = 0; axis < 2; axis++) {
            Cell d(i + 1 - axis, j + axis, read, water);
            for (double f : {0., rnd(), .5, 1.}) {
                Jet a = point(c, axis ? f : 1., axis ? 1. : f),
                    b = point(d, axis ? f : 0., axis ? 0. : f);
                maxHeight = std::max(maxHeight, std::abs(a.h - b.h));
                auto r0 = erosion::detail::Model{};
                r0.gain = 0.;
                r0.bend = 0.;
                auto s = c.sample(Jet{axis ? f : 1., 1, 0}, Jet{axis ? 1. : f, 0, 1}, r0);
                auto t = d.sample(Jet{axis ? f : 0., 1, 0}, Jet{axis ? 0. : f, 0, 1}, r0);
                // Even at protected shore transitions the stochastic component
                // has a continuous derivative. The restored bilinear does not.
                maxGap = std::max(maxGap, std::hypot(a.x - b.x - s.x + t.x, a.y - b.y - s.y + t.y));
                if (!c.protectedMask && !d.protectedMask) {
                    maxEdgeSlope = std::max(maxEdgeSlope, std::hypot(a.x - b.x, a.y - b.y));
                    edges++;
                }
            }
        }
    }
    printf("Erosion · %d probes, %d dry edges, %d shoreline, %d protected\n", n * 8, edges, crossed,
           protectedCells);
    printf("max |dheight| %.3g m · |dgrad| dry %.3g stochastic %.3g vs finite diff %.3g m/m\n",
           maxHeight, maxEdgeSlope / gridStep, maxGap / gridStep, maxGrad / gridStep);
    require(crossed > 10000 && edges > 30000, "Inadequate test coverage");
    require(maxHeight < 1.e-9 && maxGap < 1.e-8 && maxEdgeSlope < 1.e-8, "Discontinuous surface");
    require(maxGrad / gridStep < 1.e-4, "Derivative disagreement");
}

// Exercise the full R16 discontinuity range separately. The numerical
// derivative check above uses slopes representative of the survey.
void extreme() {
    Random rnd;
    constexpr int n = 10000;
    double gap = 0, gradient = 0;
    for (int it = 0; it < n; it++) {
        double z[5][5];
        for (auto &row : z) {
            for (double &h : row) {
                int code = it % 2 ? 2052 + int(rnd() * 63484) : rnd() < .5 ? 2052 : 65535;
                h = altitude(uint16_t(code));
            }
        }
        int i = int(rnd() * 16380) + 1, j = int(rnd() * 16380) + 1;
        auto read = [&](int a, int b) { return z[b - j + 1][a - i + 1]; };
        Cell c(i, j, read, 0.);
        auto [lo, hi] = std::minmax_element(c.h.begin(), c.h.end());
        for (int k = 0; k < 8; k++) {
            auto p = point(c, rnd(), rnd());
            require(p.h >= *lo - 1e-8 && p.h <= *hi + 1e-8 && std::isfinite(p.x) &&
                        std::isfinite(p.y),
                    "Extreme cell failure");
        }
        Cell other(i + 1, j, read, 0.);
        double t = rnd();
        auto p = point(c, 1., t), q = point(other, 0., t);
        gap = std::max(gap, std::abs(p.h - q.h));
        gradient = std::max(gradient, std::hypot(p.x - q.x, p.y - q.y) / gridStep);
    }
    printf("Extreme R16 · %d probes, max edge gap %.3g m and %.3g m/m\n", n * 8, gap, gradient);
    require(gap < 1.e-8 && gradient < 1.e-7, "Extreme edge discontinuity");
}

void measured(Terrain &field) {
    Random rnd;
    auto absolute = field.origin;
    int n = 0;
    double sum = 0;
    for (int i = 0; i < 50000; i++) {
        double u = rnd() * (field.width - 1), v = rnd() * (field.height - 1);
        auto lookup = [&]() {
            return erosion::surface(field, field.origin.x + u * gridStep,
                                    field.origin.y + v * gridStep);
        };
        auto result = lookup();
        double h = erosion::height(field, absolute.x + u * gridStep, absolute.y + v * gridStep);
        require(std::abs(result.height - h) < 1.e-9, "Height specialization mismatch");
        require(std::isfinite(result.height) && std::isfinite(result.dx) &&
                    std::isfinite(result.dy),
                "Non-finite terrain result");
        field.origin = absolute + V3{480000, -405000, 0};
        auto moved = lookup();
        require(std::abs(moved.height - result.height) < 1.e-7, "Lost atlas phase");
        field.origin = absolute;
        if (result.height > 0) {
            n++;
            double d = field.elevation(absolute.x + u * gridStep, absolute.y + v * gridStep) -
                       result.height;
            sum += d * d;
        }
    }
    require(n > 10000 && sum > 0, "No active displacement");
    require(erosion::surface(field, absolute.x - 1., absolute.y).height == -112., "Outside atlas");
    printf("Fjord atlas · %d dry samples, RMS displacement %.3f m\n", n, std::sqrt(sum / n));
}

void shores(const Terrain &field) {
    Lakes lakes;
    lakes.find(field);
    Random rnd;
    for (double step : {.25, .125, .0625}) {
        double gap = 0., slope = 0.;
        constexpr int count = 25000;
        double metre = step * gridStep;
        for (int n = 0; n < count; ++n) {
            double x = field.origin.x + std::floor(rnd() * (field.width - 2) / step) * metre;
            double y = field.origin.y + std::floor(rnd() * (field.height - 2) / step) * metre;
            double u = rnd(), v = rnd();
            if ((n & 31) == 0) {
                u = v = .25;
            }
            auto a = erosion::height(field, x, y, lakes.water);
            auto b = erosion::height(field, x + metre, y, lakes.water);
            auto c = erosion::height(field, x, y + metre, lakes.water);
            auto d = erosion::height(field, x + metre, y + metre, lakes.water);
            auto p = erosion::ground(field, x + u * metre, y + v * metre, lakes.water, step);
            auto dx = (u < v ? d - c : b - a) / metre, dy = (u < v ? c - a : d - b) / metre;
            double h = (1 - std::max(u, v)) * a + std::min(u, v) * d +
                       (u >= v ? b : c) * std::abs(u - v);
            gap = std::max(gap, std::abs(p.height - h));
            slope = std::max(slope, std::hypot(p.dx - dx, p.dy - dy));
        }
        printf("Triangles · %.3f m, %d probes, worst height %.3g m, gradient %.3g m/m\n", metre,
               count, gap, slope);
        require(gap < 1.e-8 && slope < 1.e-8, "Triangle contact mismatch");
    }
    int total = 0;
    for (int y = 0; y < field.height - 1; y++) {
        auto p = lakes.water.data() + y * field.width;
        for (int x = 0; x < field.width - 1; x++, p++) {
            auto [lo, hi] = std::minmax({p[0], p[1], p[field.width], p[field.width + 1]});
            if (!(lo <= .448 * 255. && hi > .448 * 255.)) {
                continue;
            }
            require(lo > 0, "Unprotected corner on an elevated shoreline");
            auto a = field.origin + V3{(x + rnd()) * gridStep, (y + rnd()) * gridStep, 0.};
            auto s = erosion::surface(field, a.x, a.y, lakes.water);
            require(std::abs(s.height - field.elevation(a.x, a.y)) < 1.e-10, "Moved lake edge");
            total++;
        }
    }
    require(total > 1000, "Insufficient shoreline coverage");
    printf("Fjord atlas · %d elevated shoreline cells preserved\n", total);
}

void benchmark(const Terrain &field) {
    constexpr int count = 4096, runs = 240;
    std::array<double, runs> elapsed{}, active{};
    double sum = 0;

    struct Point2 {
        double x, y;
    };

    std::array<Point2, count> points;
    for (int i = 0; i < count; i++) {
        points[i] = {-7320. + 2.5 * (i % 64), -5070. + 2.5 * (i / 64)};
    }
    auto measure = [&](const char *label, auto fn) {
        using Clock = std::chrono::steady_clock;
        for (int k = -30; k < runs; k++) {
            auto cpu = std::clock();
            auto t = Clock::now();
            for (auto p : points) {
                sum += fn(p.x, p.y);
            }
            double dt = std::chrono::duration<double, std::nano>(Clock::now() - t).count() / count;
            if (k >= 0) {
                elapsed[k] = dt;
                active[k] = double(std::clock() - cpu) * 1e9 / CLOCKS_PER_SEC / count;
            }
        }
        std::sort(elapsed.begin(), elapsed.end());
        std::sort(active.begin(), active.end());
        printf("%s · ns/query p50/p95/p99 wall %.2f %.2f %.2f · CPU %.2f %.2f %.2f\n", label,
               elapsed[runs / 2], elapsed[runs * 95 / 100], elapsed[runs * 99 / 100],
               active[runs / 2], active[runs * 95 / 100], active[runs * 99 / 100]);
    };
    measure("bilinear", [&](double x, double y) { return field.elevation(x, y); });
    measure("height", [&](double x, double y) { return erosion::height(field, x, y); });
    measure("height and gradient", [&](double x, double y) {
        auto r = erosion::surface(field, x, y);
        return r.height + r.dx + r.dy;
    });
    measure("triangle contact", [&](double x, double y) {
        auto r = erosion::ground(field, x + .21, y + .43, {}, .25);
        return r.height + r.dx + r.dy;
    });
    printf("checksum %.6f\n", sum);
}
} // namespace

int main(int argc, char **argv) try {
    fly::Terrain field;
    field.loadFjord();
    if (argc == 2 && std::string_view(argv[1]) == "--cost") {
        benchmark(field);
    } else {
        verify();
        extreme();
        measured(field);
        shores(field);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 1;
}
