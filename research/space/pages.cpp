#include "../../engine/visibility.hpp"
#include "../../engine/heights.hpp"
#include "time.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <numeric>
#include <random>
#include <string>

namespace {
using namespace fly;
using page_detail::Footprint;
using std::size_t;
using std::uint32_t;
constexpr double pad = 8.;
constexpr int tile = 8;
constexpr int columns = 960, rows = 640;
constexpr double extent = 128.;
constexpr double half = extent / 2 + pad;
constexpr Point origin{-columns * 64., -rows * 64., 0};
using Bounds = std::vector<PageBounds>;

struct Dataset {
    Bounds data, coarse;
    std::vector<Camera> views;
    double aspect{};
    const char *label{};

    PageGrid grid() const { return {origin, columns, rows, data, {-128., 4096.}}; }

    explicit Dataset(const char *scenario)
        : data(columns * rows), coarse(columns / tile * rows / tile), label(scenario) {
        const auto uniform = std::strcmp(label, "dense") == 0;
        const auto high = std::strcmp(label, "dive") == 0;
        const auto mountain = std::strcmp(label, "fjord") == 0;
        constexpr int perSide = gridSide * 10 / 128;
        static_assert(perSide == 320 && columns % perSide == 0 && rows % perSide == 0);
        if (uniform) {
            std::fill(data.begin(), data.end(), PageBounds{0, 80});
        } else {
            auto field = loadHeights(mountain ? "assets/fjord.efh" : "assets/olden.efh");
            for (int j = 0; j < perSide; ++j) {
                for (int i = 0; i < perSide; ++i) {
                    int low = 65535, top = 0;
                    for (int v = j * 128 / 10;
                         v <= std::min(gridSide - 1, ((j + 1) * 128 + 9) / 10); ++v) {
                        auto *p = field.data() + v * gridSide;
                        for (int u = i * 128 / 10;
                             u <= std::min(gridSide - 1, ((i + 1) * 128 + 9) / 10); ++u) {
                            low = std::min(low, int(p[u]));
                            top = std::max(top, int(p[u]));
                        }
                    }
                    // Approximate storage/occupancy until packed woodland data is present.
                    // Terrain adapted from © Kartverket CC BY 4.0, see assets/SOURCES.md.
                    if (low >= 2048 + 950 * 16 || top <= 2048) {
                        continue;
                    }
                    PageBounds b{float(altitude(low)), float(altitude(top) + 32.)};
                    for (int x = i; x < columns; x += perSide) {
                        for (int y = j; y < rows; y += perSide) {
                            data[y * columns + x] = b;
                        }
                    }
                }
            }
        }
        for (int j = 0; j < rows; ++j) {
            for (int i = 0; i < columns; ++i) {
                const auto p = data[j * columns + i];
                auto &q = coarse[(j / tile) * (columns / tile) + i / tile];
                if (p.minZ <= p.maxZ) {
                    q = q.minZ > q.maxZ
                            ? p
                            : PageBounds{std::min(q.minZ, p.minZ), std::max(q.maxZ, p.maxZ)};
                }
            }
        }
        aspect = mountain ? 718. / 1280 : 1280. / 786;
        // A deterministic sequence with translation, pitch, roll and camera jitter.
        for (int t = 0; t < 160; ++t) {
            const double a = 2 * pi * t / 160.;
            Camera c;
            c.eye = mountain ? Point{-6975.78, -5372.67, 1597.65}
                             : Point{5009.4529, 5600.4988, 985.7964};
            c.eye.y -= regionWidth * .5;
            if (uniform) {
                c.eye = {0, 0, 50};
            }
            c.eye += V3{1500 * std::sin(a), 2350 * std::sin(2 * a),
                        uniform ? 20 * std::sin(a) : 420 * std::cos(a)};
            c.axes = orientation(a,
                                 high ? rad(-88) + .02 * std::sin(a)
                                      : rad(mountain ? -33.61715 : -12.6264) + .3 * std::sin(a),
                                 .62 * std::sin(2 * a));
            c.verticalFov = rad(mountain ? 60.87043 : 47.392755);
            c.offsetX = std::remainder(.618 * t, 1.) / 640;
            c.offsetY = std::remainder(.353 * t, 1.) / 393;
            views.push_back(c);
        }
    }
};

enum Method { square, hierarchical, disk, projected, production, methods };

constexpr const char *names[]{"square", "tree8", "circle", "projected", "engine"};

inline bool inRange(double x, double y, double h, double range) {
    const auto dx = std::max(0., std::abs(x) - h), dy = std::max(0., std::abs(y) - h);
    return dx * dx + dy * dy <= range * range;
}

inline bool visible(const Footprint &view, PageBounds h, double x, double y, double extra = 0.) {
    if (h.minZ > h.maxZ) {
        return false;
    }
    for (auto &p : view.planes) {
        const auto v = p.n;
        if (x * v.x + y * v.y + p.d + (v.z > 0 ? h.maxZ : h.minZ) * v.z +
                extra * (std::abs(v.x) + std::abs(v.y)) <
            0) {
            return false;
        }
    }
    return true;
}

template <Method method>
[[gnu::noinline]] size_t select(const Dataset &s, const Camera &c, double range, uint32_t *out) {
    const auto grid = s.grid();
    auto *p = out;
    const auto emit = [&](uint32_t id) { *p++ = id; };
    if constexpr (method == production) {
        forVisiblePages(grid, c, s.aspect, range, pad, emit);
        return size_t(p - out);
    }
    const auto eye = c.eye - grid.origin;
    Footprint f(c, s.aspect, range, pad, grid.heights);
    if constexpr (method == disk || method == square || method == hierarchical) {
        f.count = 0;
    }
    const auto first = [](double x) { return std::max(0, int(std::ceil(x / extent - .5))); };
    const auto last = [](double x, int n) {
        return std::min(n - 1, int(std::floor(x / extent - .5)));
    };
    const auto limit = half + f.radius;
    const auto bottom = first(eye.y - limit), top = last(eye.y + limit, rows);
    if constexpr (method == hierarchical) {
        const auto west = first(eye.x - limit), eastEnd = last(eye.x + limit, columns);
        constexpr auto extra = 64. * (tile - 1);
        for (int j = bottom / tile; j <= top / tile; ++j) {
            const auto yc = (j + .5) * tile * extent - eye.y;
            for (int i = west / tile; i <= eastEnd / tile; ++i) {
                const auto xc = (i + .5) * tile * extent - eye.x;
                if (!inRange(xc, yc, half + extra, f.radius) ||
                    !visible(f, s.coarse[j * (columns / tile) + i], xc, yc, extra)) {
                    continue;
                }
                for (int y = std::max(bottom, j * tile); y < std::min(top + 1, (j + 1) * tile);
                     ++y) {
                    const auto dy = (y + .5) * extent - eye.y;
                    for (int x = std::max(west, i * tile);
                         x < std::min(eastEnd + 1, (i + 1) * tile); ++x) {
                        const auto dx = (x + .5) * extent - eye.x;
                        const auto id = y * columns + x;
                        if (inRange(dx, dy, half, f.radius) && visible(f, s.data[id], dx, dy)) {
                            emit(id);
                        }
                    }
                }
            }
        }
        return size_t(p - out);
    }

    for (int j = bottom; j <= top; ++j) {
        const auto y = (j + .5) * extent - eye.y;
        if constexpr (method == projected) {
            if (y < f.lowY || y > f.highY) {
                continue;
            }
        }
        double lo = -limit, hi = limit;
        if constexpr (method != square) {
            if (!f.interval(y, lo, hi)) {
                continue;
            }
        }
        const int west = first(eye.x + lo), eastEnd = last(eye.x + hi, columns);
        double bias[5];
        for (int k = 0; k < 5; ++k) {
            bias[k] = y * f.planes[k].n.y + f.planes[k].d;
        }
        for (int i = west; i <= eastEnd; ++i) {
            const auto id = j * columns + i;
            const auto h = grid.pages[id];
            if (h.minZ > h.maxZ) {
                continue;
            }
            const auto x = (i + .5) * extent - eye.x;
            if constexpr (method == square) {
                if (!inRange(x, y, half, f.radius)) {
                    continue;
                }
            }
            bool keep = true;
            for (int k = 0; k < 5; ++k) {
                const auto n = f.planes[k].n;
                if (x * n.x + n.z * (n.z >= 0 ? h.maxZ : h.minZ) + bias[k] < 0) {
                    keep = false;
                    break;
                }
            }
            if (keep) {
                emit(id);
            }
        }
    }
    return size_t(p - out);
}

void measure(const Dataset &s, double range, size_t passes) {
    std::vector<uint32_t> result(columns * rows);
    const auto run = [&](Method m, const Camera &c) {
        switch (m) {
        case square:
            return select<square>(s, c, range, result.data());
        case hierarchical:
            return select<hierarchical>(s, c, range, result.data());
        case disk:
            return select<disk>(s, c, range, result.data());
        case projected:
            return select<projected>(s, c, range, result.data());
        case production:
            return select<production>(s, c, range, result.data());
        default:
            throw std::runtime_error("invalid method");
        }
    };
    std::array<size_t, methods> kept{};
    std::array<timing::Samples, methods> times;
    for (const auto &c : s.views) {
        const auto n = run(square, c);
        std::vector<uint32_t> expected(result.begin(), result.begin() + n);
        for (int m = 0; m < methods; ++m) {
            const auto count = run(Method(m), c);
            if (m == hierarchical) {
                std::sort(result.begin(), result.begin() + count);
            }
            if (!std::includes(expected.begin(), expected.end(), result.begin(),
                               result.begin() + count)) {
                throw std::runtime_error("expected subset");
            }
            if ((m == disk || m == hierarchical) && count != n) {
                throw std::runtime_error("bad reference method");
            }
            kept[m] += count;
        }
    }
    std::array<Method, methods> order;
    for (int m = 0; m < methods; ++m) {
        order[m] = Method(m);
    }
    std::mt19937_64 rng(0x1254);
    timing::Events counters;
    for (size_t t = 0; t < passes; ++t) {
        std::shuffle(order.begin(), order.end(), rng);
        for (auto m : order) {
            size_t total = 0;
            const auto pass = [&]() {
                for (const auto &view : s.views) {
                    total += run(m, view);
                    asm volatile("" ::: "memory");
                }
            };
            pass();
            times[m].push_back(timing::measure(counters, s.views.size(), 2, pass));
            if (total != 3 * kept[m]) {
                throw std::runtime_error("unstable count");
            }
        }
    }
    for (int m = 0; m < methods; ++m) {
        std::printf("%s,%u,%zu,%s,%.3f,%.3f,%.3f", s.label, unsigned(range), passes, names[m],
                    double(kept[m]) / s.views.size(),
                    times[m].quantile([&](size_t i) { return times[m][i].cpu; }, 9),
                    times[m].quantile([&](size_t i) { return times[m][i].wall; }, 9));
        times[m].print(times[square]);
    }
    std::fflush(stdout);
}
} // namespace

int main(int argc, char **argv) {
    const auto passes = argc > 1 ? std::stoul(argv[1]) : 21;
    const auto r = argc > 2 ? std::stod(argv[2]) : 3500.;
    std::fprintf(stderr, "%s CPU %d %zu passes, field adapted from © Kartverket CC BY 4.0\n",
                 __VERSION__, sched_getcpu(), passes);
    std::puts("dataset,range,passes,method,mean_pages,p90_cpu_ns,p90_wall_ns,cpu_ns,wall_ns,cycles,"
              "instructions,speedup10,speedup50,speedup90,wins");
    for (const char *name : {"dense", "olden", "fjord", "dive"}) {
        measure(Dataset(name), r, passes);
    }
}
