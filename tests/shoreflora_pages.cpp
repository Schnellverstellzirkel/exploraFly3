#include "shoreflora.hpp"
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <random>
#include <set>
#include <string_view>

using namespace fly;
using namespace fly::shore;

namespace {
constexpr VkExtent2D size{1920, 1080};
constexpr double height = 321.5;

void expect(bool condition, const char *label) {
    if (!condition) {
        throw std::runtime_error(label);
    }
}

uint64_t token(Group g) {
    return (uint64_t(g.level) << 32) | g.origin;
}

struct Test {
    Terrain f;
    Tiles tiles;
    Parameters p;
    std::array<Group, maxGroups> active{};
    std::mt19937 rng{0x49ea};

    Test() {
        f.width = 4 * gridSide;
        f.height = 4 * gridSide;
        f.origin = {-83549.315, 93472.192, 0};
        tiles.trees.resize(16);
        auto h = uint16_t((height + 128) * 16);
        for (auto &t : tiles.trees) {
            t.nodes.resize(87381, Range{h, h});
        }
    }

    uint32_t groups(const Camera &c, double density) {
        return select(f, tiles, c, size, density, p, active);
    }

    double random() { return double(rng()) / 4294967296.; }

    void verify() {
        // Worst possible population with every diameter at its upper
        // limit and no habitat or frustum rejection. Vary subcell phase.
        unsigned peakCells = 0;
        for (int v = 0; v <= 20; ++v) {
            for (int u = 0; u <= 20; ++u) {
                unsigned accepted = 0;
                for (int y = -45; y <= 45; ++y) {
                    for (int x = -45; x <= 45; ++x) {
                        double dx = std::max(0., std::abs(x + .5 - u * .05) - .5);
                        double dy = std::max(0., std::abs(y + .5 - v * .05) - .5);
                        accepted += dx * dx + dy * dy <= 44.001 * 44.001;
                    }
                }
                peakCells = std::max(peakCells, accepted);
            }
        }
        expect(peakCells * 6 + chartLimit <= maxInstances, "stream overflow");
        printf("worst-case per-octave population sampled over 441 phases %u\n", peakCells);
        unsigned n = 0, passed = 0, peak = 0, total = 0;
        for (int trial = 0; trial < 1024; ++trial) {
            auto xy = [&] {
                if (trial % 3 == 0) {
                    return double(int(5 * random())) * regionWidth + (random() - .5) * 16.;
                }
                if (trial % 3 == 1) {
                    return double(int(1280 * random())) * pageMetres;
                }
                return random() * 4. * regionWidth;
            };
            V3 offset{xy(), xy(), height + 1. + std::pow(random(), 3) * 240.};
            Camera c{f.origin + offset,
                     orientation(2 * pi * random(), pi * random() - pi * .5, pi * random()),
                     rad(28. + 100. * random())};
            c.offsetX = (random() - .5) * .003;
            c.offsetY = (random() - .5) * .005;
            auto lens = c.lens(double(size.width) / size.height);
            double density = 96. + 224. * random();
            uint32_t count = groups(c, density);
            expect(count <= maxGroups, "group overflow");
            peak = std::max(peak, count);
            total += count;
            std::set<uint64_t> ids;
            for (unsigned k = 0; k < count; ++k) {
                auto g = active[k];
                expect(g.level <= 5, "invalid octave");
                unsigned x = g.origin & 65535u, y = g.origin >> 16;
                expect(x < 40960 && y < 40960 && x % (1 << g.level) == 0 && y % (1 << g.level) == 0,
                       "invalid tile");
                expect(ids.emplace(token(g)).second, "duplicate group");
            }
            // Independent random support points, over all six octaves,
            // including chart edges and the exact 128m page boundaries.
            for (int j = 0; j < 320; ++j) {
                unsigned level = unsigned(j % 6);
                double span = double(4 << level), rMax = span * .05;
                double metres =
                    std::clamp(.5 * size.height / std::tan(.5 * c.verticalFov) / 5., 48., 110.);
                double reach = std::min({550., density * 1.75, rMax * metres});
                double r = reach * std::sqrt(random()), a = 2. * pi * random();
                double x = offset.x + r * std::cos(a), y = offset.y + r * std::sin(a);
                double z = height - r * r / (2. * 6371000.);
                V3 root = {x - offset.x, y - offset.y, z - offset.z};
                if (x < 0 || y < 0 || x >= 4. * regionWidth || y >= 4. * regionWidth ||
                    norm2(root) >= reach * reach) {
                    continue;
                }
                V3 sample = root + V3{random() - .5, random() - .5, random() - .5} * rMax;
                auto projection = lens.project(sample);
                ++n;
                if (projection.z <= 0 || projection.z > 1 || std::abs(projection.x) > 1 ||
                    std::abs(projection.y) > 1) {
                    continue;
                }
                uint32_t i = uint32_t(x / span) << level, k = uint32_t(y / span) << level;
                expect(ids.contains(token({i | (k << 16), level})), "visible support was culled");
                ++passed;
            }
        }
        printf("1,024 random cameras %u probes, %u in-frustum, mean %.1f groups, peak %u\n", n,
               passed, total / 1024., peak);
        Camera c{f.origin + V3{20200., 21000., height + 20.}, orientation(.1, rad(-90)), rad(100)};
        expect(groups(c, 168) > 0, "no flat field");
        f.regions.set(0, 0, Region::dunes);
        expect(groups(c, 168) == 0, "non-Norway region");
        f.regions.set(0, 0, Region::olden);
        for (auto &value : tiles.trees.front().nodes) {
            value = {0, 2048};
        }
        expect(groups(c, 168) == 0, "sea-only pages");
    }

    void bench() {
        using Clock = std::chrono::steady_clock;
        constexpr int blocks = 256, repeats = 32;
        for (int test = 0; test < 3; ++test) {
            Camera c{f.origin + V3{20200., 21000.,
                                   height + (test == 0   ? 810.
                                             : test == 1 ? 70.
                                                         : 8.)},
                     orientation(.1, rad(test == 2 ? -90. : -10.)), rad(60)};
            uint64_t sum = 0;
            std::array<double, blocks> stats;
            for (int k = 0; k < blocks; ++k) {
                auto start = Clock::now();
                for (int i = 0; i < repeats; ++i) {
                    c.eye.x += .125;
                    sum += groups(c, 168.);
                }
                stats[k] = std::chrono::duration<double, std::micro>(Clock::now() - start).count() /
                           repeats;
            }
            std::sort(stats.begin(), stats.end());
            printf("%s mean %.1f groups p50 %.3fus p95 %.3fus p99 %.3fus\n",
                   test == 0   ? "cruise"
                   : test == 1 ? "descent"
                               : "low nadir",
                   double(sum) / (blocks * repeats), stats[128], stats[243], stats[253]);
        }
    }
};
} // namespace

int main(int argc, char **argv) try {
    Test test;
    if (argc > 1 && std::string_view(argv[1]) == "bench") {
        test.bench();
    } else {
        test.verify();
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
