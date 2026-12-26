#include "contact.surface.hpp"
#include <chrono>
#include <cstdio>

using namespace fly;

namespace {
// Interpolate an explicit triangle from three independent CPU lookups at
// render vertices. We only use this as a reference in the offline test.
double barycentric(const Terrain &t, Point p) {
    double step = contact::spacing;
    Point a = t.origin + V3{std::floor((p.x - t.origin.x) / step) * step,
                            std::floor((p.y - t.origin.y) / step) * step, 0};
    V3 q = (p - a) / step;
    Point b = a + (q.x >= q.y ? east : north) * step;
    Point d = a + (east + north) * step;
    double h = (1 - std::max(q.x, q.y)) * t.elevation(a.x, a.y) +
               std::abs(q.x - q.y) * t.elevation(b.x, b.y) +
               std::min(q.x, q.y) * t.elevation(d.x, d.y);
    return std::max(0., h);
}

template <class Sample> void time(const char *label, Sample sample) {
    constexpr int n = 128, blocks = 640;
    double values[blocks]{};
    double sum = 0.;
    for (int k = -24; k < blocks; k++) {
        Point p{-9000 + double(k * 28), 1200. + 4800. * std::sin(.03 * k)};
        auto a = std::chrono::steady_clock::now();
        for (int i = 0; i < n; ++i) {
            sum += sample(p + V3{.52, -.19, 0} * i);
        }
        auto b = std::chrono::steady_clock::now();
        if (k >= 0) {
            values[k] = std::chrono::duration<double>(b - a).count() * 1e9 / n;
        }
    }
    std::sort(values, values + blocks);
    std::printf("  %-12s ns median %.2f p95 %.2f p99 %.2f checksum %.3f\n", label,
                values[blocks / 2], values[blocks * 95 / 100], values[blocks * 99 / 100], sum);
}
} // namespace

int main(int argc, char **) {
    bool passed = true;
    for (auto asset : {"assets/olden.efh", "assets/fjord.efh", "assets/skye.efh"}) {
        Terrain t;
        t.load({&asset, 1}, 1);
        std::puts(asset);
        auto &v = t.values;
        double positive = 0., negative = 0.;
        Point high{}, low{};
        for (int y = 0; y < t.height - 1; ++y) {
            for (int x = 0; x < t.width - 1; ++x) {
                int k = y * t.width + x;
                int cross = v[k] + v[k + t.width + 1] - v[k + t.width] - v[k + 1];
                double deviation = cross / (16. * 4 * contact::cuts * contact::cuts);
                if (deviation <= positive && deviation >= negative) {
                    continue;
                }
                // The extrema for each unclipped fine cell occur at
                // the midpoint of its common diagonal.
                for (int i = 0; i < contact::cuts; ++i) {
                    for (int j = 0; j < contact::cuts; ++j) {
                        Point p = t.origin + V3{x * gridStep + (i + .5) * contact::spacing,
                                                y * gridStep + (j + .5) * contact::spacing};
                        double error = contact::ground(t, p) - t.ground(p);
                        if (error > positive) {
                            positive = error;
                            high = p;
                        }
                        if (error < negative) {
                            negative = error;
                            low = p;
                        }
                    }
                }
            }
        }
        std::printf("  midpoint Δ %.5f m at %.2f %.2f, %+.5f m at %.2f %.2f\n", negative, low.x,
                    low.y, positive, high.x, high.y);
        double rms = 0., worst = 0.;
        uint32_t seed = 418;
        auto sample = [&] {
            seed = 1664525u * seed + 1013904223u;
            return (seed + .5) / 4294967296.;
        };
        constexpr int count = 100000;
        for (int i = 0; i < count; ++i) {
            Point p = t.origin + V3{.271828 + (t.width - 2) * gridStep * sample(),
                                    .314159 + (t.height - 2) * gridStep * sample()};
            double h = contact::ground(t, p);
            double diff = h - t.ground(p);
            rms += diff * diff;
            worst = std::max(worst, std::abs(h - barycentric(t, p)));
        }
        std::printf("  bilinear rms %.4f m · max barycentric error %.3g m\n",
                    std::sqrt(rms / count), worst);
        passed &= worst < 1e-8;
        if (argc > 1) {
            time("bilinear", [&](Point p) { return t.ground(p); });
            time("triangles", [&](Point p) { return contact::ground(t, p); });
            time("explicit", [&](Point p) { return barycentric(t, p); });
        }
    }
    return !passed;
}
