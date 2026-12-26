#include "legacy.hpp"
#include "stamp.hpp"
#include "resident_runs.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <stdexcept>
#include <sys/resource.h>
using namespace fly;
using namespace fly::resident;

namespace {
using resident_lab::Mark;

void same(const Lakes &ref, const Lakes &candidate) {
    if (ref.water.size() != candidate.water.size() ||
        ref.bodies.size() != candidate.bodies.size()) {
        throw std::runtime_error("Size mismatch");
    }
    if (ref.water != candidate.water) {
        throw std::runtime_error("Lake mask mismatch");
    }
    for (size_t j = 0; j < ref.bodies.size(); j++) {
        const auto &a = ref.bodies[j], &b = candidate.bodies[j];
        if (norm2(a.centre - b.centre) != 0 || norm2(a.half - b.half) != 0 || a.cells != b.cells) {
            throw std::runtime_error("Body mismatch");
        }
    }
}

void verify(const Terrain &t) {
    Lakes baseline, candidate;
    resident_lab::reference(baseline, t);
    candidate.find(t);
    same(baseline, candidate);
}

void dryCases() {
    Terrain t;
    Lakes result;
    // At a tile seam the equal-level neighbour must not capture the dry land.
    for (bool horizontal : {false, true}) {
        t.width = horizontal ? gridSide + 32 : 29;
        t.height = horizontal ? 29 : gridSide + 32;
        t.values.assign(t.width * t.height, 4817);
        for (auto region : {Region::sea, Region::dunes, Region::canyon}) {
            for (int dry : {0, 1}) {
                t.regions = {};
                t.regions.set(horizontal ? dry : 0, horizontal ? 0 : dry, region);
                result.find(t);
                int expected = (dry ? gridSide : 32) * 29;
                if (result.bodies.size() != 1 || result.bodies[0].cells != expected) {
                    throw std::runtime_error("Flood crossed a dry seam");
                }
            }
        }
    }

    for (const char *path : {"assets/dunes.efh", "assets/canyon.efh"}) {
        t.load({&path, 1}, 1);
        Lakes baseline;
        resident_lab::reference(baseline, t, false);
        result.find(t);
        if (!result.bodies.empty() ||
            std::any_of(result.water.begin(), result.water.end(), [](auto c) { return c; })) {
            throw std::runtime_error("Elevated water in dry survey");
        }
        int cells = 0;
        for (auto &lake : baseline.bodies) {
            cells += lake.cells;
        }
        std::fprintf(stderr, "%s · %zu false lakes, %d cells eliminated\n", path,
                     baseline.bodies.size(), cells);
    }
}

void randomCases() {
    std::minstd_rand gen{22517};
    Terrain t;
    t.origin = {3386.5, -41019., .5};
    for (int i = 0; i < 2000; ++i) {
        t.width = gen() % 179;
        t.height = gen() % 113;
        t.values.resize(t.width * t.height);
        int base = int(std::array{2047, 2048, 2049, 2050, 39000, 65535, 65534, 33011}[gen() % 8]);
        for (auto &c : t.values) {
            c = base;
            if (gen() % 9 == 0) {
                c += int(gen() % 7) - 3;
            }
            if (i % 4 == 0 && gen() % 3 == 0) {
                c = 0;
            }
        }
        for (unsigned j = 0; j < (gen() % 17); ++j) {
            int x0 = gen() % (t.width + 1), y0 = gen() % (t.height + 1);
            int x1 = std::min(t.width, x0 + int(gen() % 91));
            int y1 = std::min(t.height, y0 + int(gen() % 71));
            uint16_t code = base + (int(gen() % 13) - 6);
            for (int y = y0; y < y1; ++y) {
                std::fill(t.values.data() + y * t.width + x0, t.values.data() + y * t.width + x1,
                          code);
            }
        }
        verify(t);
    }
    std::fprintf(stderr, "verified 2000 irregular grids\n");
}
} // namespace

int main(int argc, char **argv) try {
    if (argc == 1) {
        randomCases();
        dryCases();
        return 0;
    }
    if (argc < 4) {
        std::fprintf(stderr, "usage: resident-runs [REPEATS COLUMNS FILE...]\n");
        return 2;
    }
    int repeats = std::atoi(argv[1]);
    Terrain t;
    t.load({argv + 3, size_t(argc - 3)}, std::atoi(argv[2]));
    if (repeats < 0) {
        while (repeats++ < 0) {
            std::vector<Lake> bodies;
            Runs runs;
            Mark clock;
            runs.find(t, bodies);
            clock.elapsed("runs");
        }
        return 0;
    }
    for (int r = 0; r < repeats; r++) {
        Mark clock;
        Lakes baseline, candidate;
        Runs runs;
        auto reference = [&] {
            resident_lab::reference(baseline, t);
            clock.elapsed("old");
        };
        auto trial = [&] {
            runs.find(t, candidate.bodies);
            clock.elapsed("runs");
            runs.mask(t.width, t.height, candidate.water);
            clock.elapsed("mask");
        };
        if (r & 1) {
            trial();
            reference();
        } else {
            reference();
            trial();
        }
        same(baseline, candidate);
        if (!r) {
            std::fprintf(stderr, "%d × %d · %zu lakes · %zu runs · capacity %zu bytes\n", t.width,
                         t.height, candidate.bodies.size(), runs.spans.size(),
                         runs.spans.capacity() * sizeof(Run));
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 3;
}
