#include "detect.hpp"
#include <chrono>
#include <cstdio>
#include <string_view>

namespace {
using namespace treetops;
constexpr int n = source::N, margin = 8;

float sq(float x) {
    return x * x;
}

struct Scores {
    int observations{}, actual{}, inferred{}, both{};
    double sum{}, abs{}, sq{}, volume{};
    std::vector<float> err;

    void add(float z, float p) {
        observations++;
        actual += z >= 3.5f;
        inferred += p >= 3.5f;
        both += (z >= 3.5f && p >= 3.5f);
        double d = p - z;
        sum += d;
        abs += std::abs(d);
        sq += d * d;
        volume += z;
        err.push_back(std::abs(d));
    }

    void report(const char *label) {
        if (!observations) {
            return;
        }
        double m = 1. / observations;
        std::sort(err.begin(), err.end());
        auto q = [&](double v) { return err[size_t((err.size() - 1) * v)]; };
        printf("%18s  n %7d h %.2f cov %.4f obs %.4f iou %.4f prec %.4f rec %.4f mae %.3f rms %.3f "
               "bias %+.3f · median %.3f p90 %.3f p99 %.3f\n",
               label, observations, volume * m, inferred * m, actual * m,
               double(both) / (actual + inferred - both), double(both) / inferred,
               double(both) / actual, abs * m, std::sqrt(sq * m), sum * m, q(.5), q(.9), q(.99));
    }
};

float ground(const Input &data, float x, float y) {
    x -= .5f;
    y -= .5f;
    const auto *p = data.map.ground.data() + int(x) + n * int(y);
    auto row = [&](int i) { return p[i] + (x - int(x)) * (p[i + 1] - p[i]); };
    return row(0) + (y - int(y)) * (row(n) - row(0));
}

struct Stats {
    Scores all, low, middle, high, dense, steep, naive, pointed;
    double footprint{}, observed{}, probabilistic[3]{};
    int count = 0;

    void test(const Input &data, int x0, int y0, const std::vector<Crown> &peaks) {
        count += int(peaks.size());
        std::vector<float> predicted(block * block), cone(block * block);
        std::vector<int> depth(block * block);
        for (auto c : peaks) {
            float x = (c.x + .5f) / 16, y = (c.y + .5f) / 16, r = c.radius / 32.f,
                  h = c.height / 6.f;
            float base = ground(data, x, y);
            for (int b = std::max(y0, int(y - r)); b <= std::min(y0 + block - 1, int(y + r)); ++b) {
                for (int a = std::max(x0, int(x - r)); a <= std::min(x0 + block - 1, int(x + r));
                     ++a) {
                    float ratio = (sq(a + .5f - x) + sq(b + .5f - y)) / sq(r);
                    if (ratio > 1) {
                        continue;
                    }
                    float p = base + h * (1 - .5f * ratio) - data.map.ground[a + b * n];
                    auto &z = predicted[(a - x0) + block * (b - y0)];
                    z = std::max(z, p);
                    int id = (a - x0) + block * (b - y0);
                    ++depth[id];
                    float top =
                        base + h * (1 - .5f * std::sqrt(ratio)) - data.map.ground[a + b * n];
                    cone[id] = std::max(cone[id], top);
                }
            }
        }
        for (int y = margin; y < block - margin; y++) {
            for (int x = margin; x < block - margin; x++) {
                int a = x + x0, b = y + y0;
                if (!withheld(a, b) || data.ndvi(a, b) < .6f) {
                    continue;
                }
                int k = a + b * n;
                const auto *p = data.map.ground.data() + k;
                if (p[0] < sea + 1 || p[0] > sea + 900) {
                    continue;
                }
                float grade = std::hypot(p[2] - p[-2], p[2 * n] - p[-2 * n]) * .25f;
                float z = data.map.cover[k], estimate = predicted[x + y * block];
                if (grade > 1.5f) {
                    steep.add(z, estimate);
                    continue;
                }
                all.add(z, estimate);
                pointed.add(z, cone[x + y * block]);
                int overlaps = depth[x + y * block];
                footprint += overlaps > 0;
                observed += source::smooth(2, 5, z);
                constexpr double fills[] = {.666, .740, .762};
                for (int j = 0; j < 3; j++) {
                    probabilistic[j] += 1 - std::pow(1 - fills[j], overlaps);
                }
                auto &bin = grade < .5f ? low : grade < 1.f ? middle : high;
                bin.add(z, estimate);
                if (z >= 3.5f) {
                    dense.add(z, estimate);
                }
                const auto *v = data.map.cover.data() + k;
                naive.add(z, .25f * (v[-1] + v[1] + v[-n] + v[n]));
            }
        }
    }

    void report(const char *name, double time) {
        printf("%s %d detections across selected tiles %.1f ms extraction\n", name, count, time);
        all.report("all");
        pointed.report("cone");
        printf("mask hard %.4f, lidar smooth(2,5) %.4f, independent spruce/pine/birch %.4f %.4f "
               "%.4f\n",
               footprint / all.observations, observed / all.observations,
               probabilistic[0] / all.observations, probabilistic[1] / all.observations,
               probabilistic[2] / all.observations);
        low.report("grade <.5");
        middle.report("grade .5..1");
        high.report("grade 1..1.5");
        steep.report("grade >1.5");
        dense.report("h >=3.5");
        naive.report("4-neighbour DEM");
    }
};
} // namespace

int main(int argc, char **argv) try {
    TIFFSetWarningHandler(nullptr);
    std::string_view mode = argc > 1 ? argv[1] : "dev";
    if (mode != "test" && mode != "dev" && mode != "all") {
        throw std::runtime_error("Expected dev, test, or all.");
    }
    Input data;
    for (auto method :
         {Method::fixed, Method::adaptive, Method::segmented, Method::variable, Method::envelope}) {
        Stats stats;
        double elapsed = 0;
        for (int y = 0; y < n; y += block) {
            for (int x = 0; x < n; x += block) {
                int fold = (x / block + 3 * (y / block)) % 5;
                if (mode == "test" ? fold != 2 : mode == "dev" ? fold != 0 : false) {
                    continue;
                }
                auto start = std::chrono::steady_clock::now();
                auto peaks = detect(data, x, y, method, true);
                elapsed += std::chrono::duration<double, std::milli>(
                               std::chrono::steady_clock::now() - start)
                               .count();
                stats.test(data, x, y, peaks);
            }
        }
        stats.report(method == Method::fixed       ? "raw CHM, fixed"
                     : method == Method::adaptive  ? "DSM, adaptive"
                     : method == Method::segmented ? "DSM, segmented"
                     : method == Method::variable  ? "CHM, segmented"
                                                   : "surface envelope",
                     elapsed);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
