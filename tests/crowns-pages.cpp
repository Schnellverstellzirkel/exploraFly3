#include "crowns.hpp"
#include "lanes.hpp"
#include "read_pack.hpp"
#include "survey.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string_view>

namespace {
using namespace fly;

void check(bool valid, const char *message) {
    if (!valid) {
        throw std::runtime_error(message);
    }
}

struct RegionTest {
    Terrain atlas;
    Survey coverage;
    std::vector<uint32_t> lane;
    std::vector<Crown> swath;
    std::array<Crown, crownCapacity> out, other;
    std::array<PackedCrown, crownCapacity> packed, shifted;
    const char *names[2]{"assets/fjord.efh", "assets/olden.efh"};

    RegionTest() {
        warmCrowns();
        atlas.load(names, 2);
        coverage.read(atlas);
        lane = lanes::read("assets/lanes.efl");
        swath = readCrowns();
    }

    void unsupported() {
        check(!fillCrowns(out, atlas, coverage, Region::dunes, 0), "Unexpected unsurveyed region");
        check(!fillCrowns(out, atlas, coverage, Region::fjord, 320 * 320),
              "Unexpected invalid page");
        check(!fillCrowns(out, atlas, Survey{}, Region::olden, 0), "Unexpected missing survey");
        bool caught = false;
        try {
            fillCrowns({}, atlas, coverage, Region::olden, 0);
        } catch (const std::length_error &) {
            caught = true;
        }
        check(caught, "Missing capacity check");
    }

    void planted() {
        // A farm near the east side of Oldevatnet, outside the measured swath.
        constexpr unsigned page = (20480 + 4882) / 128 + 320 * ((20480 - 2202) / 128);
        constexpr Crown tree{uint16_t(((20480 + 4882) % 128) * 16),
                             uint16_t(((20480 - 2202) % 128) * 16), 63, 91};
        auto n = fillCrowns(out, atlas, coverage, Region::olden, page, lane, swath);
        coverage.planted = {{Survey::pages + page - 1, tree},
                            {Survey::pages + page, tree},
                            {Survey::pages + page + 1, tree}};
        auto grown = fillCrowns(other, atlas, coverage, Region::olden, page, lane, swath);
        auto span = fillCrownPage(packed, atlas, coverage, Region::olden, page, lane, swath);
        check(grown == n + 1 && span.count == grown, "Planted tree page range");
        check(!std::memcmp(out.data(), other.data(), n * sizeof(Crown)) &&
                  !std::memcmp(&other[n], &tree, sizeof(Crown)),
              "Unexpected change to native forest");
        check((packed[n].size >> 16) == (tree.height | (unsigned(tree.radius) << 8)),
              "Loss of planted crown dimensions");
        coverage.planted.clear();
    }

    void run(Region region, bool full) {
        size_t rows = 0, measured = 0, occupied = 0, maxCrowns = 0;
        auto island = unsigned(region);
        constexpr unsigned side = 2564;
        auto classes = readPack("assets/species.zst", side * side / 2, true);
        std::array<unsigned, 4> agree{}, classified{};
        size_t packedRows = 0;
        Terrain single;
        single.load({&names[island], 1}, 1, {1e6, -2e6, 0});
        for (unsigned page = 0; page < 320 * 320; ++page) {
            const int x = (int(page % 320) - 160) * 128, y = (int(page / 320) - 160) * 128;
            bool overlaps =
                region == Region::olden && x + 128 > 2800 && x < 6896 && y + 128 > 1000 && y < 5096;
            if (!full && !overlaps && page % 31) {
                continue;
            }
            auto n = fillCrowns(out, atlas, coverage, region, page, lane, swath);
            check(n <= out.size(), "Page overflow");
            auto span = fillCrownPage(packed, atlas, coverage, region, page, lane, swath);
            check(span.count == n && (span.count > 0) == (span.minZ <= span.maxZ), "Packed bounds");
            size_t current = 0;
            if (page % 31 == 0) {
                auto k = fillCrowns(other, single, coverage, region, page, lane, swath);
                check(k == n && !std::memcmp(out.data(), other.data(), n * sizeof(Crown)),
                      "Layout affected forest");
                auto again = fillCrownPage(shifted, single, coverage, region, page, lane, swath);
                check(again.count == span.count && again.minZ == span.minZ &&
                          again.maxZ == span.maxZ &&
                          !std::memcmp(shifted.data(), packed.data(),
                                       span.count * sizeof(PackedCrown)),
                      "Layout affected packed forest");
            }
            auto expected =
                overlaps ? crownPage(swath, page - 160 * 321) : std::span<const Crown>{};
            check(expected.size() <= n, "Measured crowns missing");
            for (size_t i = 0; i < expected.size(); ++i) {
                auto c = out[i], s = expected[i];
                check(c.x + (x - 2800) * 16 == s.x && c.y + (y - 1000) * 16 == s.y &&
                          c.height == s.height && c.radius == s.radius,
                      "Measured crown changed");
            }
            for (size_t i = 0; i < n; ++i) {
                auto c = out[i];
                check(c.x < 2048 && c.y < 2048 && c.height >= 21 && c.height <= 240 && c.radius > 0,
                      "Invalid generated crown");
                double u = x + (c.x + .5) / 16, v = y + (c.y + .5) / 16;
                double z = atlas.elevation(u + 40960 * island, v);
                check(z > 1. / 32, "Tree rooted at water level");
                double flare = .085 * c.radius / 32;
                if (full) {
                    for (int a : {-1, 1}) {
                        for (int b : {-1, 1}) {
                            double soil =
                                atlas.elevation(u + 40960 * island + a * flare, v + b * flare);
                            check(soil > 1. / 32, "Trunk flare reaches water");
                        }
                    }
                }
                // Reconstruct the rational reference from the double-precision
                // terrain API. The lattice spacing exceeds roundoff here.
                auto units = std::llround((z + 128.) * 1638400.);
                if (units > 2048 * 102400 + 32768) {
                    check(current < span.count, "Missing packed tree");
                    auto t = packed[current++];
                    check(t.kind() < 3, "Missing species model");
                    // Compare the resulting mix with the original 16 m grid
                    // at the measured bin centre, independent of placement.
                    unsigned east = unsigned(u + 20480 + (island ? 0 : 8)) / 16 + 2;
                    unsigned north = unsigned(v + 20480 + (island ? 8 : 0)) / 16 + 2;
                    unsigned k = east + side * (north + island * side);
                    unsigned type = (classes[k / 4] >> (2 * (k % 4))) & 3u;
                    classified[type]++;
                    agree[type] += type == t.kind() + 1;
                    check(t.xy() == ((32 * c.x + 16) | ((32u * c.y + 16) << 16)) &&
                              (t.size >> 16) == (c.height + 256u * c.radius),
                          "Changed bin centre");
                    double zq = (t.size & 65535) / 16. - 128;
                    check((t.size & 65535) == (units + 51200) / 102400 &&
                              std::abs(z - zq) <= 1. / 32 + 1e-8,
                          "Root rounding");
                    check(span.minZ <= z - .1 * c.height / 6 - .25 &&
                              span.maxZ >= z + 1.15 * c.height / 6 + .25,
                          "Bounds exclude canopy");
                }
                if (overlaps && i >= expected.size()) {
                    check(!(u > 2801.5 && u < 6894.5 && v > 1001.5 && v < 5094.5),
                          "Synthetic tree inside survey");
                }
                check(lanes::clearance(lane, int(island), u + 20480, v + 20480) >=
                          std::max(i < expected.size() ? .2 : .35, flare) - 1e-6,
                      "Road clearance violation");
            }
            check(current == span.count, "Extra packed tree");
            packedRows += current;
            rows += n;
            measured += expected.size();
            occupied += n > 0;
            maxCrowns = std::max(n, maxCrowns);
        }
        check(rows >= 100000, "Missing coherent forest");
        check(measured == (region == Region::olden ? swath.size() : 0), "Incomplete survey");
        for (unsigned type = 1; type <= 3; ++type) {
            check(2 * agree[type] > classified[type], "Lost regional species dominance");
        }
        printf("%zu GPU records · ", packedRows);
        printf("Region %u · %zu occupied pages, %zu trees (%zu measured), max %zu/page\n", island,
               occupied, rows, measured, maxCrowns);
    }
};
} // namespace

int main(int argc, char **argv) try {
    RegionTest data;
    data.unsupported();
    data.planted();
    bool full = argc > 1 && std::string_view(argv[1]) == "full";
    data.run(Region::olden, full);
    data.run(Region::fjord, full);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
