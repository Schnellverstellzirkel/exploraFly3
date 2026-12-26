#include "contact.bounds.hpp"
#include "contact.hull.hpp"
#include <chrono>
#include <cstdio>
#include <filesystem>

using namespace fly;

namespace {
using contact::Bounds;

double sample() {
    static uint32_t seed = 13487813u;
    seed = seed * 1664525u + 1013904223u;
    return (seed + .5) / 4294967296.;
}

Bounds draw(V3 p) {
    double theta = 2 * pi * sample();
    V3 next = p + V3{.52 * std::cos(theta), .52 * std::sin(theta), .2 * (sample() - .5)};
    return Bounds::sweep(p, next, contact::Hull::radius + contact::cushion);
}

double fine(const Terrain &t, const Bounds &b) {
    auto range = contact::Footprint::cover<contact::cuts>(t, b);
    double high = 0.;
    for (int y = range.y0; y < range.y1; ++y) {
        for (int x = range.x0; x < range.x1; ++x) {
            auto c = contact::Patch(t, x / contact::cuts, y / contact::cuts)
                         .cell(x % contact::cuts, y % contact::cuts);
            high = std::max({high, c.sw, c.se, c.ne, c.nw});
        }
    }
    return high;
}

template <class Query> void time(const char *label, Query query) {
    constexpr int n = 96;
    std::array<double, 512> ns{};
    double sum = 0.;
    for (auto &dt : ns) {
        std::array<Bounds, n> spans;
        V3 p{sample() * 2 * regionWidth, sample() * 2 * regionWidth};
        for (int i = 0; i < n; ++i) {
            spans[i] = draw(p + V3{.43 * i, -.37 * i});
        }
        auto a = std::chrono::steady_clock::now();
        for (auto &b : spans) {
            sum += query(b);
        }
        dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count() * 1.e9 / n;
    }
    std::sort(ns.begin(), ns.end());
    std::printf("  %-9s ns median %.2f p95 %.2f p99 %.2f · %.2f\n", label, ns[256], ns[486],
                ns[506], sum);
}
} // namespace

int main(int argc, char **) {
    const char *map[]{"assets/fjord.efh", "assets/olden.efh",  "assets/skye.efh",
                      "assets/dunes.efh", "assets/canyon.efh", "assets/tundra.efh"};
    for (auto &path : map) {
        if (!std::filesystem::exists(path)) {
            path = nullptr;
        }
    }
    Terrain t;
    t.load(map, 2, {0x1p28 + .5, -0x1p28 + .25});
    int errors = 0;
    for (int tile = 0; tile < 6; ++tile) {
        if (!map[tile]) {
            continue;
        }
        constexpr int count = 16384;
        constexpr double agl[]{5, 10, 15, 25, 50, 100};
        int rejected[6]{}, flat = 0, clear = 0;
        double gap = 0., words = 0.;
        for (int n = 0; n < count; ++n) {
            V3 centre{(tile % 2 + sample()) * regionWidth, (tile / 2 + sample()) * regionWidth};
            double h = contact::ground(t, t.origin + centre);
            auto b = draw(centre + zenith * h);
            auto r = contact::relief(t, b);
            auto range = contact::Footprint::cover(t, b);
            words += (range.x1 - range.x0 + 1) * (range.y1 - range.y0 + 1);
            double f = fine(t, b);
            for (int i = 0; i < 6; ++i) {
                rejected[i] += b.low.z + agl[i] > r.high;
            }
            flat += r.flat;
            clear += b.low.z + 15. > f;
            gap += r.high - f;
            errors += r.high < f || (r.flat && r.high != f);
            for (int k = 0; k < 8; ++k) {
                double x = std::lerp(b.low.x, b.high.x, sample()),
                       y = std::lerp(b.low.y, b.high.y, sample());
                double z = contact::ground(t, t.origin + V3{x, y});
                errors += z > r.high || (r.flat && z != r.high);
            }
        }
        std::printf("%-20s %.2f words · flat %.2f%% · rejected ", map[tile], words / count,
                    100. * flat / count);
        for (int n : rejected) {
            std::printf("%.2f%% ", 100. * n / count);
        }
        std::printf("· fine 15 m %.2f%% · gap %.2f m\n", 100. * clear / count, gap / count);
    }
    std::printf("%dx%d atlas · violations %d\n", t.width, t.height, errors);
    if (argc > 1) {
        time("bounds", [&](auto &b) {
            auto r = contact::relief(t, b);
            return r.high + .1 * r.flat;
        });
        time("fine", [&](auto &b) { return fine(t, b); });
    }
    return errors != 0;
}
