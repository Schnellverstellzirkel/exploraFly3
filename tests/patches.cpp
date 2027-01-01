#include "patches.hpp"
#include <chrono>
#include <cstdio>
#include <stdexcept>
using namespace fly;
using Clock = std::chrono::steady_clock;

namespace {
void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

double sq(double x) {
    return x * x;
}

double gap(double a, double b, double c) {
    return std::max({b - a, a - c, 0.});
}
} // namespace

int main() try {
    Terrain field;
    field.loadFjord();
    Tiles tiles;
    auto start = Clock::now();
    tiles.build(field);
    double init = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    std::vector<Patch> result(maxPatches);
    std::vector<unsigned short> assignment(leaves * leaves);
    int edges = 0;
    for (int k = 0; k < 24; k++) {
        Camera cam{
            {16500. * std::sin(k * .35), 15600. * std::sin(k * 1.7), 15. * std::pow(1.34, k % 23)},
            orientation(.7 * k, -.05 * k, .85 * k)};
        auto p = cam.eye - field.origin;
        double lower = tiles.clearance2(field, cam.eye), trueClosest = sq(cam.eye.z);
        double density = k % 3 == 0 ? 96. : k % 3 == 1 ? 156. : 320.;
        int count = tiles.select(field, cam, 1.8, density, lower, result, false);
        std::fill(assignment.begin(), assignment.end(), 65535);
        for (int i = 0; i < count; i++) {
            auto a = result[i];
            int w = int(a.step * patchCells) / patchSide;
            for (int y = 0; y < w; y++) {
                for (int x = 0; x < w; x++) {
                    int id = (int(a.y) / patchSide + y) * leaves + int(a.x) / patchSide + x;
                    require(assignment.at(id) == 65535, "Overlap");
                    assignment[id] = i;
                }
            }
        }
        auto edge = [&](int a, int b, int x, int y, int dx, int dy) {
            auto fine = result[a], coarse = result[b];
            if (fine.step == coarse.step) {
                return;
            }
            if (fine.step > coarse.step) {
                std::swap(fine, coarse);
            }
            require(fine.step * 2 == coarse.step, "Two-level jump");
            double dmin =
                std::max(lower, sq(gap(p.x, x * smallestSpan, (x + dx) * smallestSpan)) +
                                    sq(gap(p.y, y * smallestSpan, (y + dy) * smallestSpan)));
            require(dmin + 1e-5 >= sq(fine.range), "Fine edge has extra vertex");
            for (int u = 0; u <= 1; ++u) {
                double d = std::max(lower, sq(p.x - (x + u * dx) * smallestSpan) +
                                               sq(p.y - (y + u * dy) * smallestSpan));
                require(d <= sq(coarse.range * morphStart), "Coarse edge moved");
            }
            edges++;
        };
        for (int y = 0; y < leaves; y++) {
            for (int x = 0; x < leaves; x++) {
                int i = y * leaves + x;
                require(assignment[i] < count, "Hole");
                if (x) {
                    edge(assignment[i - 1], assignment[i], x, y, 0, 1);
                }
                if (y) {
                    edge(assignment[i - leaves], assignment[i], x, y, 1, 0);
                }
                auto box = tiles.trees.front().at(0, x, y);
                trueClosest = std::min(trueClosest,
                                       sq(gap(p.x, x * smallestSpan, (x + 1) * smallestSpan)) +
                                           sq(gap(p.y, y * smallestSpan, (y + 1) * smallestSpan)) +
                                           sq(gap(p.z, altitude(box.lo), altitude(box.hi))));
            }
        }
        require(std::abs(trueClosest - lower) < 1e-4, "Invalid clearance lower bound");
    }
    // The limit applies to a whole frustum. Exhausting a short test buffer
    // must produce exactly the same cover as selecting the coarser view directly.
    Camera zoom{{-6975., -5372., 1597.}, orientation(rad(-2.), rad(-33.))};
    const double lower = tiles.clearance2(field, zoom.eye);
    double wide = viewDensity(zoom, 1080, 168.);
    zoom.verticalFov = rad(8.);
    double close = viewDensity(zoom, 1080, 168.);
    require(close > 6. * wide, "Focal length does not control terrain spacing");
    Camera narrow = zoom;
    narrow.verticalFov = rad(4.7);
    double demand = viewDensity(narrow, 1080, 168.);
    require(demand > 2048. && demand <= maxViewDensity,
            "Sensor pitch capped before the telephoto band");
    require(std::abs(1080. / (2. * std::tan(.5 * narrow.verticalFov) * demand) - 4.) < 1.e-4,
            "Projected edge no longer tracks the sensor");
    require(viewDensity(narrow, 2160, 168.) == maxViewDensity,
            "Extreme zoom exceeded the bounded patch density");
    MeshLimits limits;
    int zoomCount = tiles.select(field, zoom, 16. / 9, close, lower, result, true, &limits);
    require(zoomCount > 2, "No terrain in zoom test");
    std::vector<Patch> shortBuffer(zoomCount / 2);
    int m = tiles.select(field, zoom, 16. / 9, close, lower, shortBuffer, true, &limits);
    require(m > 0 && limits.density < close && limits.density >= minDensity, "No density fallback");
    require(tiles.select(field, zoom, 16. / 9, limits.density, lower, result) == m,
            "Truncated fallback");
    for (int i = 0; i < m; ++i) {
        auto a = result[i], b = shortBuffer[i];
        require(a.x == b.x && a.y == b.y && a.step == b.step && a.range == b.range,
                "Inconsistent patch collapse");
    }
    start = Clock::now();
    constexpr int frames = 1600;
    int total = 0, maxCount = 0;
    for (int i = 0; i < frames; i++) {
        Camera c{{3100 * std::sin(.003 * i), 7650 + 1700 * std::sin(.01 * i),
                  550 + 410 * std::cos(.006 * i)},
                 orientation(.004 * i, .2 * std::sin(.01 * i))};
        auto d2 = tiles.clearance2(field, c.eye);
        int n = tiles.select(field, c, 16. / 9, 160, d2, result);
        total += n;
        maxCount = std::max(maxCount, n);
    }
    double us = std::chrono::duration<double, std::micro>(Clock::now() - start).count() / frames;
    printf(
        "LOD · %d mixed edges valid · init %.1f ms · mean %.1f µs · %d patches/frame · peak %d\n",
        edges, init, us, total / frames, maxCount);
    return 0;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
