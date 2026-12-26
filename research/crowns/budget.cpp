#include "crowns.hpp"
#include "lanes.hpp"
#include "survey.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <stdexcept>

namespace {
using namespace fly;
constexpr int side = 320;
using Counts = std::vector<uint32_t>;

// Conservative for every possible camera position inside an anchor page.
// The nearest point in the target page lies at least max(0, abs(d)-1)
// page widths from the eye on each axis. Include the crown overhang.
Counts sumAround(const Counts &input, int metres, unsigned quantum) {
    std::array<int, side + 1> sums{};
    Counts out(side * side);
    int radius = metres + 10, pages = radius / 128 + 1;
    for (int row = 0; row < side; ++row) {
        for (int x = 0; x < side; ++x) {
            unsigned n = input[row * side + x];
            sums[x + 1] = sums[x] + int((n + quantum - 1) / quantum * quantum);
        }
        for (int dy = -pages; dy <= pages; ++dy) {
            if (row + dy < 0 || row + dy >= side) {
                continue;
            }
            int y = std::max(0, std::abs(dy) - 1) * 128;
            int half = 1 + int(std::sqrt(double(radius * radius - y * y))) / 128;
            auto p = out.data() + (row + dy) * side;
            for (int x = 0; x < side; ++x) {
                p[x] += sums[std::min(side, x + half + 1)] - sums[std::max(0, x - half)];
            }
        }
    }
    return out;
}

void report(const std::array<Counts, 2> &regions) {
    for (int range : {4000, 4128, 4256, 4384, 4512, 4640, 5000, 5500}) {
        unsigned groups = 0;
        for (auto &counts : regions) {
            auto projected = sumAround(counts, range, 32);
            groups += *std::max_element(projected.begin(), projected.end()) / 32;
        }
        // Include one near-geometry group per live tree in each of two
        // frames, in addition to the complete 32-tree billboard batches.
        auto lists = 2 * (groups + 65536);
        for (unsigned quantum : {1u, 32u, 128u, 256u}) {
            unsigned combined = 0;
            printf("%d m round %u", range, quantum);
            for (auto &counts : regions) {
                auto projected = sumAround(counts, range, quantum);
                auto max = std::max_element(projected.begin(), projected.end());
                int page = int(max - projected.begin());
                combined += *max;
                printf(" · %u at (%d,%d)", *max, page % 320, page / 320);
            }
            printf(" · both %u (%.2f MiB), with two group lists %.2f MiB\n", combined,
                   combined / 131072., (combined + lists) / 131072.);
        }
    }
}
} // namespace

int main() try {
    const char *names[] = {"assets/fjord.efh", "assets/olden.efh"};
    Terrain field;
    field.load(names, 2);
    Survey survey;
    survey.read(field);
    auto lanesData = lanes::read("assets/lanes.efl");
    auto trees = readCrowns();
    std::array<Counts, 2> counts;
    std::array<PackedCrown, crownCapacity> out;
    for (unsigned island = 0; island < 2; ++island) {
        auto &c = counts[island];
        c.resize(side * side);
        for (unsigned id = 0; id < c.size(); ++id) {
            c[id] = fillCrownPage(out, field, survey, Region(island), id, lanesData, trees).count;
        }
    }
    report(counts);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
