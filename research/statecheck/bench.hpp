#pragma once
#include "projected.hpp"
#include "selector.hpp"
#include "compatible.hpp"
#include <chrono>
#include <cstdio>

namespace statecheck {
using namespace fly;
using Method = Plane (*)(const Terrain &, std::span<const Lake>, const Camera &, double);

inline Plane original(const Terrain &, std::span<const Lake> lake, const Camera &eye, double) {
    return baselinePlane(lake, eye);
}

inline Plane supported(const Terrain &, std::span<const Lake> lake, const Camera &eye, double) {
    return choosePlane(lake, eye);
}

inline Plane proposed(const Terrain &, std::span<const Lake> lake, const Camera &eye, double aspect) {
    return mirrorView(lake, eye, aspect);
}

constexpr Method methods[]{original,
                           supported,
                           projectedPlane<4>,
                           compatiblePlane<false, false>,
                           compatiblePlane<true, false>,
                           compatiblePlane<true, true>,
                           proposed};
constexpr const char *names[]{"prior", "support", "4x4", "family", "camera", "cosine", "live"};
static_assert(std::size(methods) == std::size(names));
constexpr size_t countMethods = std::size(methods);

template <class Atlas> inline void cost(const Atlas &atlas) {
    using Clock = std::chrono::steady_clock;
    constexpr int loops = 9;
    double sum = 0.;
    std::array<std::vector<double>, std::size(methods)> times;
    for (int test = 0; test < 3; ++test) {
        auto views = atlas.views(test, 192);
        for (int pass = 0; pass < loops; ++pass) {
            for (size_t j = 0; j < views.size(); ++j) {
                auto &camera = views[j];
                for (size_t k = 0; k < std::size(methods); ++k) {
                    auto id = (pass + j + k) % std::size(methods);
                    auto before = Clock::now();
                    Plane p = methods[id](atlas.field, atlas.lakes.bodies, camera, atlas.aspect);
                    auto after = Clock::now();
                    sum += p.weight + p.level;
                    if (pass) {
                        times[id].push_back(
                            std::chrono::duration<double, std::nano>(after - before).count());
                    }
                }
            }
        }
    }
    for (size_t k = 0; k < std::size(methods); ++k) {
        auto &sample = times[k];
        if (sample.empty()) {
            continue;
        }
        std::sort(sample.begin(), sample.end());
        std::printf("  %s wall ns/call n=%zu p50 %.0f p95 %.0f p99 %.0f\n", names[k], sample.size(),
                    sample[sample.size() / 2], sample[sample.size() * 95 / 100],
                    sample[sample.size() * 99 / 100]);
    }
    std::printf("  sum %.9f\n", sum);
}

// Evaluate the actual selector input footprint without copying a second
// terrain atlas. Three survey regions repeated as the northern row.
struct SixTiles {
    std::vector<Lake> bodies;
    std::vector<Camera> views;
    int count{};

    template <class Atlas> void add(const Atlas &atlas) {
        if (count >= 3) {
            return;
        }
        for (int row = 0; row < 2; ++row) {
            V3 translation{regionWidth * count, regionWidth * row, 0.};
            for (auto b : atlas.lakes.bodies) {
                b.centre += translation;
                bodies.push_back(b);
            }
            for (int category = 0; category < 3; ++category) {
                for (auto camera : atlas.views(category, 192)) {
                    camera.eye += translation;
                    views.push_back(camera);
                }
            }
        }
        ++count;
    }

    void measure() const {
        if (count != 3 || views.empty()) {
            return;
        }
        using Clock = std::chrono::steady_clock;
        std::array<std::vector<double>, 2> times;
        double sum = 0.;
        constexpr auto before = baselinePlane;
        constexpr auto after = mirrorPlane;
        constexpr decltype(&mirrorPlane) selectors[]{before, after};
        for (int pass = 0; pass < 6; ++pass) {
            for (size_t j = 0; j < views.size(); ++j) {
                for (int k = 0; k < 2; ++k) {
                    auto id = (pass + j + k) & 1;
                    auto start = Clock::now();
                    auto p = selectors[id](bodies, views[j]);
                    auto stop = Clock::now();
                    sum += p.level + p.weight;
                    if (pass) {
                        times[id].push_back(
                            std::chrono::duration<double, std::nano>(stop - start).count());
                    }
                }
            }
        }
        std::printf("Six-tile proxy %zu bodies, %zu bytes of metadata, sum %.9f\n", bodies.size(),
                    sizeof(Lake) * bodies.size(), sum);
        for (int i = 0; i < 2; ++i) {
            auto &series = times[i];
            std::sort(series.begin(), series.end());
            size_t n = series.size();
            std::printf("  %s wall ns/call n=%zu p50 %.0f p95 %.0f p99 %.0f p99.9 %.0f\n",
                        i ? "live" : "prior", n, series[n / 2], series[n * 95 / 100],
                        series[n * 99 / 100], series[n * 999 / 1000]);
        }
        // Independent broad-phase count, using the unpruned angular estimate.
        // All benchmark eye heights exceed the near-plane regularizer.
        std::vector<double> scores;
        size_t peak = 0, final = 0, over = 0;
        for (const auto &camera : views) {
            scores.clear();
            const double span = 2. * std::tan(.5 * camera.verticalFov);
            double best = .033 * span * span;
            for (const auto &lake : bodies) {
                double score = visibility<true, true, true>(lake, camera).score;
                if (score > .5 * best) {
                    scores.push_back(score);
                }
                best = std::max(best, score);
            }
            auto kept = std::count_if(scores.begin(), scores.end(),
                                      [&](double value) { return value > .5 * best; });
            peak = std::max(peak, scores.size());
            final = std::max(final, size_t(kept));
            over += scores.size() > 8;
        }
        std::printf("  %zu / %zu lists >8 entries, max %zu initially and %zu after pruning\n", over,
                    views.size(), peak, final);
    }
};

struct Movement {
    int count{}, switches{}, visibleSwitches{}, large{};
    double peak{}, levelStep{};

    void add(Plane old, Plane next) {
        ++count;
        if (std::min(old.weight, next.weight) > .5) {
            levelStep = std::max(levelStep, std::abs(old.level - next.level));
        }
        bool changed = std::abs(old.level - next.level) > .75;
        double delta =
            changed ? std::max(old.weight, next.weight) : std::abs(next.weight - old.weight);
        peak = std::max(peak, delta);
        switches += changed;
        visibleSwitches += changed && delta > .25;
        large += delta > .25;
    }
};

template <class Atlas> inline void motion(const Atlas &atlas) {
    std::array<Movement, std::size(methods)> stats{};
    for (int test = 0; test < 3; ++test) {
        auto views = atlas.views(test, atlas.holdout ? 72 : 24);
        for (auto camera : views) {
            auto initial = camera;
            auto v = initial.axes.forward;
            v = unit({v.x, v.y, 0.}) * (atlas.holdout ? 156. : 125.);
            std::array<Plane, std::size(methods)> last{};
            bool history = false;
            for (int i = 0; i < 240; ++i) {
                double t = (i - 120) / 120.;
                camera.eye = initial.eye + v * t;
                if (atlas.field.ground(camera.eye) + 2 > camera.eye.z) {
                    history = false;
                    continue;
                }
                auto yaw = orientation((atlas.holdout ? -.62 : .35) * t);
                camera.axes = {yaw.world(initial.axes.right), yaw.world(initial.axes.forward),
                               yaw.world(initial.axes.up)};
                for (size_t k = 0; k < std::size(methods); ++k) {
                    auto p = methods[k](atlas.field, atlas.lakes.bodies, camera, atlas.aspect);
                    if (history) {
                        stats[k].add(last[k], p);
                    }
                    last[k] = p;
                }
                history = true;
            }
        }
    }
    for (size_t k = 0; k < std::size(methods); ++k) {
        auto &s = stats[k];
        std::printf("  %s %d moving samples, %d switches, %d abrupt, %d jumps >25%%, peak %.3g, "
                    "step %.4g m\n",
                    names[k], s.count, s.switches, s.visibleSwitches, s.large, s.peak, s.levelStep);
    }
}
} // namespace statecheck
