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

void shelves() {
    // Alternate 2.5:1 faces with reverse 0.5:1 shelves, leaving every
    // 10 m control on the original 45 degree plane. A centre-only slope
    // test cannot distinguish the two, even with no position jitter.
    Terrain slope;
    slope.width = slope.height = gridSide;
    slope.values.resize(gridArea);
    for (int j = -2; j < 17; ++j) {
        for (int i = -2; i < 17; ++i) {
            slope.values[2048 + i + gridSide * (2048 + j)] = 2048 + 160 * (18 + i);
        }
    }
    Survey survey;
    survey.cells[0].assign(gridArea, 0xe0d5);
    constexpr unsigned page = 160 * 321;
    std::array<Crown, crownCapacity> plane, ledges;
    auto n = fillCrowns(plane, slope, survey, Region::fjord, page);
    auto &words = slope.grades.words;
    constexpr unsigned offset = Grades::header + Grades::directory;
    words.resize(offset + Grades::block);
    words[0] = Grades::header;
    std::fill_n(words.begin() + Grades::header, Grades::directory, offset);
    // Even columns are unmodified. Odd columns rise 3.75 m.
    std::fill_n(words.begin() + offset, Grades::block, 15u | ((480u * 16 + 15) << 16));
    auto count = fillCrowns(ledges, slope, survey, Region::fjord, page);
    std::array<PackedCrown, crownCapacity> packed;
    auto range = fillCrownPage(packed, slope, survey, Region::fjord, page);
    check(range.count == count, "Changed shelf membership during packing");
    size_t kept = 0;
    for (size_t i = 0; i < n; ++i) {
        if ((plane[i].x / 40) & 1) {
            check(kept < count && !std::memcmp(&ledges[kept], &plane[i], sizeof(Crown)),
                  "Lost a supported shelf tree");
            ++kept;
        }
    }
    check(count && count < n && count == kept, "Tree on an unsupported cliff");
    unsigned shifted = 0;
    for (size_t i = 0; i < count; ++i) {
        double x = (ledges[i].x + .5) / 16.;
        double rise = 1.5 * (5. - std::fmod(x, 5.));
        auto tree = packed[i];
        check(std::abs(altitude(uint16_t(tree.size)) - (180. + x + rise)) <= 1. / 32,
              "Incorrect quarter-grid shelf height");
        // All 5 m vertices still belong to the initial plane.
        bool lower = .75 * rise > .3125;
        check((tree.site & PackedCrown::middle) == (lower ? 16u << 16 : PackedCrown::middle),
              "Incorrect intermediate support code");
        shifted += lower;
    }
    check(shifted > 0 && shifted < count, "Missing intermediate support cases");
}

// Independent double-precision triangle using the public terrain and
// grade accessors. Only partially blended grade samples can incur the
// extra 1/512 m rounding from the integer quarter-grid evaluation.
void support(const Terrain &field, double x, double y, PackedCrown tree, CrownRange span) {
    // Subtract the quarter-grid origin first. Equal fractions must stay
    // equal even when only one axis is on a shifted atlas tile.
    double e = x - field.origin.x, n = y - field.origin.y;
    int i = int(e / 2.5), j = int(n / 2.5);
    double u = (e - 2.5 * i) / 2.5, v = (n - 2.5 * j) / 2.5;
    bool full = true, partial = false;
    auto point = [&](int a, int b) {
        auto code = field.grades.at(a, b);
        unsigned weight = code & 15;
        full &= weight == 15;
        partial |= weight && weight != 15;
        return field.elevation(field.origin.x + 2.5 * a, field.origin.y + 2.5 * b) +
               (int16_t(code) >> 4) / 128. * (weight / 15.);
    };
    double a = point(i, j), c = point(i + 1, j + 1);
    double b = u >= v ? point(i + 1, j) : point(i, j + 1);
    double z = (1. - std::max(u, v)) * a + std::abs(u - v) * b + std::min(u, v) * c;
    double packed = altitude(uint16_t(tree.size));
    check(std::abs(std::max(z, 1. / 16) - packed) <= 1. / 32 + (partial ? 1. / 512 : 0.) + 1e-8,
          "Root rounding");
    check(full == bool(tree.site & PackedCrown::middle), "Missing root detail flag");
    check(span.minZ <= packed - CrownRange::morphReach &&
              span.maxZ >= packed + CrownRange::morphReach,
          "Bounds exclude a morphed root");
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

    void stencils() {
        // Visit all cell offsets in 40 m pages, across dictionary, full
        // resolution and empty regions, using a deterministic stride.
        for (int j = 0; j < atlas.height - 1; j += 13) {
            for (int i = 0; i < atlas.width - 1; i += 17) {
                auto tile = atlas.grades.stencil(i, j);
                for (int v = 0; v <= 4; ++v) {
                    for (int u = 0; u <= 4; ++u) {
                        check(tile.at(u, v) == atlas.grades.at(4 * i + u, 4 * j + v),
                              "Mismatch decoding a shared grade edge");
                    }
                }
            }
        }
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
                    support(atlas, u + 40960 * island, v, t, span);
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
    shelves();
    RegionTest data;
    data.unsupported();
    data.stencils();
    data.planted();
    bool full = argc > 1 && std::string_view(argv[1]) == "full";
    data.run(Region::olden, full);
    data.run(Region::fjord, full);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
