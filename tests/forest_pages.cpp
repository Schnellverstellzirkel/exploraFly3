#include "forest_pages.hpp"
#include "lanes.hpp"
#include <cstdio>
#include <cstring>
#include <stdexcept>
using namespace fly;

int main() try {
    const char *names[] = {"assets/olden.efh", "assets/fjord.efh"};
    Terrain field;
    field.load(names, 2);
    Survey cover;
    cover.read(field);
    auto roads = lanes::read("assets/lanes.efl");
    auto crowns = readCrowns();
    warmCrowns();
    auto mapped = std::make_unique_for_overwrite<PackedCrown[]>(ForestPages::capacity);
    auto state = std::make_unique<ForestPages>(field, Survey(cover));
    std::array<PackedCrown, crownCapacity> expected{};
    unsigned checked = 0, nonempty[2]{}, peak = 0, crossed = 0;

    struct Live {
        unsigned first, count;
        std::vector<PackedCrown> values;
    };

    std::vector<Live> last[framesInFlight];
    auto verify = [&](unsigned frame, Point eye) {
        last[frame].clear();
        auto result = state->update(frame, eye, mapped.get());
        peak = std::max(peak, result.liveChunks);
        // An unwaited frame must retain the identical instance bytes.
        for (auto &active : last) {
            for (auto &run : active) {
                if (std::memcmp(mapped.get() + run.first, run.values.data(),
                                run.count * sizeof(PackedCrown))) {
                    throw std::runtime_error("Overwrote forest in flight");
                }
            }
        }
        int x = int(std::floor((eye.x - field.origin.x) / pageMetres)),
            y = int(std::floor((eye.y - field.origin.y) / pageMetres));
        for (auto d : std::array<std::pair<int, int>, 9>{{{0, 0},
                                                          {1, 0},
                                                          {0, -1},
                                                          {-1, 1},
                                                          {31, 0},
                                                          {0, -31},
                                                          {-31, 0},
                                                          {0, 31},
                                                          {22, -22}}}) {
            int px = x + d.first, py = y + d.second;
            if (px < 0 || py < 0 || px >= state->width || py >= state->height) {
                continue;
            }
            Region region = field.regions.at(px / 320, py / 320);
            auto ref =
                fillCrownPage(expected, field, cover, region, px % 320 + 320 * py, roads, crowns);
            auto bounds = state->bounds[px + py * state->width];
            if (bounds.minZ != ref.minZ || bounds.maxZ != ref.maxZ) {
                throw std::runtime_error("Stale page bounds");
            }
            unsigned got = 0;
            state->visit(px, py, [&](crown_stream::Run run) {
                if (run.first + run.count > ForestPages::capacity || got != run.source ||
                    got + run.count > ref.count) {
                    throw std::runtime_error("Forest run out of range");
                }
                const auto *bytes = mapped.get() + run.first;
                if (std::memcmp(bytes, expected.data() + got, run.count * sizeof(PackedCrown)) ||
                    std::memcmp(bytes, state->trees.get() + run.first,
                                run.count * sizeof(PackedCrown))) {
                    throw std::runtime_error("Stale forest instance");
                }
                last[frame].push_back({run.first, run.count, {bytes, bytes + run.count}});
                got += run.count;
            });
            if (got != ref.count) {
                throw std::runtime_error("Hole in guaranteed forest radius");
            }
            ++checked;
            if (got) {
                ++nonempty[px / 320];
            }
        }
    };
    // 1,025 m/s at 120 Hz, crossing 128 m boundaries in both directions.
    for (unsigned i = 0; i < 384; ++i) {
        double t = (i < 192 ? i : 383 - i) / 120.;
        verify(i % framesInFlight, {5384. - 200. * t, 2890. + 1005. * t, 280.});
        crossed += (i % 15) == 0;
    }
    for (unsigned i = 0; i < 12; ++i) {
        verify((i / 2) % framesInFlight, {regionWidth - 7040., -4800., 306.});
        verify((i + 1) % framesInFlight, {4820., 3740., 508.});
        verify(i % framesInFlight, {2000000., 2000000., 5000.});
    }
    printf("Forest · %u page checks · Olden %u and Geiranger %u nonempty · %u peak chunks of %u\n",
           checked, nonempty[0], nonempty[1], peak, crown_stream::chunks);
    if (!nonempty[0] || !nonempty[1] || peak >= crown_stream::chunks || !crossed) {
        throw std::runtime_error("Insufficient coverage");
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 1;
}
