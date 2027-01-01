#include "crowns.hpp"
#include "lanes.hpp"
#include "survey.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <stdexcept>
#include <string_view>

namespace {
using namespace fly;
using Clock = std::chrono::steady_clock;
using Tick = std::chrono::duration<double, std::milli>;

struct Scene {
    Terrain field;
    Survey survey;
    std::vector<uint32_t> laneWords;
    std::vector<Crown> trees;
    std::array<Crown, crownCapacity> out;
    std::array<PackedCrown, crownCapacity> packed;

    enum Mode { raw, fused, separate } mode = raw;

    double guard = 0;

    Scene() {
        const char *names[] = {"assets/fjord.efh", "assets/olden.efh"};
        field.load(names, 2);
        survey.read(field);
        laneWords = lanes::read("assets/lanes.efl");
        trees = readCrowns();
    }

    size_t query(Region region, int x, int y) {
        uint32_t id = uint32_t(x + y * 320);
        if (mode == fused) {
            auto range = fillCrownPage(packed, field, survey, region, id, laneWords, trees);
            if (range.count) {
                guard += packed[range.count - 1].xy() + range.minZ + range.maxZ;
            }
            return range.count;
        }
        auto n = fillCrowns(out, field, survey, region, id, laneWords, trees);
        if (mode == raw) {
            return n;
        }
        size_t used = 0;
        float low = 4096, high = -128;
        for (auto c : std::span{out}.first(n)) {
            uint32_t u = 32u * c.x + 16, v = 32u * c.y + 16;
            double east = field.origin.x + regionWidth * unsigned(region) + 128 * x + u / 512.;
            double north = field.origin.y + 128 * y + v / 512.;
            double ground = field.elevation(east, north);
            if (ground <= .02) {
                continue;
            }
            uint32_t z = uint32_t(std::lround((ground + 128.) * 16.));
            packed[used++] = {u | (v << 16),
                              z | (uint32_t(c.height) << 16) | (uint32_t(c.radius) << 24)};
            float h = c.height / 6.f;
            low = std::min(low, float(ground) - .1f * h - .25f);
            high = std::max(high, float(ground) + 1.15f * h + .25f);
        }
        if (used) {
            guard += packed[used - 1].xy() + low + high;
        }
        return used;
    }

    void full(Region region) {
        std::vector<int> counts;
        counts.reserve(320 * 320);
        size_t rows = 0;
        auto cpu = std::clock();
        auto start = Clock::now();
        for (int y = 0; y < 320; y++) {
            for (int x = 0; x < 320; x++) {
                auto n = query(region, x, y);
                if (n) {
                    counts.push_back(int(n));
                }
                rows += n;
            }
        }
        auto elapsed = Tick(Clock::now() - start).count();
        double used = 1000. * (std::clock() - cpu) / CLOCKS_PER_SEC;
        std::sort(counts.begin(), counts.end());
        auto q = [&](double f) { return counts[size_t((counts.size() - 1) * f)]; };
        printf("Region %d %zu rows, %zu occupied of 102400, p50/%d p95/%d p99/%d max/%d · CPU %.2f "
               "ms wall %.2f ms\n",
               int(region), rows, counts.size(), q(.5), q(.95), q(.99), q(1), used, elapsed);
    }

    void synthesize(const char *features, const char *target, bool includeMeasured) {
        if (!includeMeasured) {
            std::ifstream input(features, std::ios::binary);
            for (int y = 0; y < 409; y++) {
                for (int x = 0; x < 409; x++) {
                    float row[7];
                    if (!input.read(reinterpret_cast<char *>(row), sizeof row)) {
                        throw std::runtime_error("Need crown-calibrate output");
                    }
                    auto &code = survey.cells[1][2048 + 280 + x + (2048 + 100 + y) * 4096];
                    code = uint16_t((code & 4095) | (int(row[6]) << 12));
                }
            }
            trees.clear();
        }
        std::ofstream output(target, std::ios::binary);
        size_t rows = 0;
        for (int y = 1000 / 128; y <= (1000 + 4095) / 128; ++y) {
            for (int x = 2800 / 128; x <= (2800 + 4095) / 128; ++x) {
                auto n = query(Region::olden, 160 + x, 160 + y);
                for (auto c : std::span{out}.first(n)) {
                    if (c.x >= 2048 || c.y >= 2048 || c.height < 21 || c.height > 240 ||
                        !c.radius) {
                        throw std::runtime_error("Bad synthetic record");
                    }
                    int u = x * 2048 - 2800 * 16 + c.x, v = y * 2048 - 1000 * 16 + c.y;
                    if (unsigned(u) >= 65536 || unsigned(v) >= 65536) {
                        continue;
                    }
                    c.x = uint16_t(u);
                    c.y = uint16_t(v);
                    output.write(reinterpret_cast<char *>(&c), sizeof c);
                    ++rows;
                }
            }
        }
        output.close();
        if (!output) {
            throw std::runtime_error("Failed validation write");
        }
        printf("%zu %s survey rows\n", rows, includeMeasured ? "combined" : "synthetic");
    }

    void rolling(Region region) {
        constexpr double range = 4000. / 128;
        std::vector<std::pair<int, int>> rim, disk;
        for (int x = -31; x <= 31; ++x) {
            for (int y = -31; y <= 31; ++y) {
                if (x * x + y * y > range * range) {
                    continue;
                }
                disk.emplace_back(x, y);
                if (x * x + (y + 1) * (y + 1) > range * range) {
                    rim.emplace_back(x, y);
                }
            }
        }
        std::vector<double> refresh;
        size_t maxRows = 0, total = 0;
        for (int pass = 0; pass < 4; ++pass) {
            for (auto list : {std::span{disk}, std::span{rim}}) {
                int east = 160 + (region == Region::olden ? 4500 : -2000) / 128;
                for (int y = 125; y <= 225; ++y) {
                    if (list.size() == disk.size() && y != 184) {
                        continue;
                    }
                    size_t rows = 0;
                    auto start = Clock::now();
                    for (auto [u, v] : list) {
                        rows += query(region, east + u, y + v);
                    }
                    auto ms = Tick(Clock::now() - start).count();
                    if (list.size() == disk.size()) {
                        printf("4000 m disk, %zu pages, %zu rows %.2f ms\n", list.size(), rows, ms);
                    } else {
                        maxRows = std::max(maxRows, rows);
                        total += rows;
                        refresh.push_back(ms);
                    }
                }
            }
        }
        std::sort(refresh.begin(), refresh.end());
        auto q = [&](double f) { return refresh[size_t((refresh.size() - 1) * f)]; };
        printf("128 m shift north · %zu new pages mean %zu max %zu crowns · p50 %.3f p95 %.3f p99 "
               "%.3f max %.3f ms wall\n",
               rim.size(), total / refresh.size(), maxRows, q(.5), q(.95), q(.99), q(1));
    }
};

} // namespace

int main(int argc, char **argv) try {
    Scene scene;
    if (argc == 4) {
        scene.synthesize(argv[1], argv[3], true);
        scene.synthesize(argv[1], argv[2], false);
        return 0;
    }
    bool once = argc > 1 && std::string_view(argv[1]) == "once";
    if (argc > 1 && std::string_view(argv[1]) == "packed") {
        scene.mode = Scene::fused;
    }
    if (argc > 1 && std::string_view(argv[1]) == "separate") {
        scene.mode = Scene::separate;
    }
    auto start = Clock::now();
    warmCrowns();
    printf("Dictionary prewarm %.3f ms\n", Tick(Clock::now() - start).count());
    for (auto region : {Region::olden, Region::fjord}) {
        scene.full(region);
        if (!once) {
            scene.rolling(region);
        }
    }
    if (scene.mode != Scene::raw) {
        printf("Guard %.9g\n", scene.guard);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
