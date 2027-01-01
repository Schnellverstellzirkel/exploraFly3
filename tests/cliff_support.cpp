#include "cliff_exposure.hpp"
#include "contact.lakes.hpp"
#include "survey.hpp"
#include <cstdio>
#include <cstdlib>

using namespace fly;
namespace {
void require(bool ok, const char *description) {
    if (!ok) {
        std::fprintf(stderr, "Cliff support failed · %s\n", description);
        std::exit(1);
    }
}
} // namespace

int main() {
    Terrain field;
    field.width = field.height = gridSide;
    field.values.assign(gridArea, 2048 + 16 * 600);
    field.regions.set(0, 0, Region::olden);
    // Inclined test outcrops at block corners, boundary and a known crown.
    auto patch = [&](int x, int y) {
        for (int j = -10; j <= 11; ++j) {
            for (int i = -10; i <= 11; ++i) {
                field.values[(y + j) * gridSide + x + i] += i * 264 + j * 59;
            }
        }
    };
    patch(32, 32);
    patch(4080, 4080);
    patch(2328, 2148);
    patch(640, 640);
    patch(320, 320);
    Survey cover;
    cover.observed.push_back({1, 1, 80, 40});
    cover.planted.push_back({Survey::pages + 50 * 321, {5, 7, 92, 52}});
    auto &words = field.grades.words;
    words.resize(Grades::header + Grades::directory);
    words[0] = Grades::header;
    unsigned first = words.size();
    field.grades.transport[0] = first + Grades::block;
    // The eastern block carries a road, its western neighbour a mobile outcrop.
    words[Grades::header + 7 + 1024 * 8] = first;
    words[Grades::header + 6 + 1024 * 8] = first + Grades::block;
    ContactLakes lakes;
    lakes.row.resize(gridSide + 1);
    std::fill(lakes.row.begin() + 321, lakes.row.end(), 1);
    lakes.spans.push_back({319, 321});
    joint::Exposure mask;
    require(mask.build(field, &cover, &lakes), "missing tile");
    require(!mask.at(28, 32), "slip crosses road");
    require(bool(mask.at(24, 32)), "fine survey host incorrectly pinned");
    require(!mask.at(2328, 2148).weight(2, 2), "observed tree root");
    require(!mask.at(640, 640).weight(2, 2), "planted tree root");
    require(!mask.at(320, 320).weight(1, 1), "standing water");
    require(!mask.at(0, 0) && !mask.at(gridSide, 0) && !mask.at(-4, 0), "missing data");
    std::vector<uint32_t> tail;
    std::array<uint32_t, 16> directory{};
    mask.pack(tail, directory, words.size());
    require(directory[0] == words.size() && directory[1] == 0, "grade prefix missing");
    auto gpu = words;
    gpu.insert(gpu.end(), tail.begin(), tail.end());
    // Match joint_support.glsl for the inclines, including every shared
    // edge, the last partial word of a row and both sides of a page.
    size_t tested = 0, nonzero = 0;
    for (int y = 0; y < gridSide; y += 4) {
        for (int x = 0; x < gridSide; x += 4) {
            auto window = mask.at(x, y);
            if (!window) {
                continue;
            }
            for (int j = 0; j <= 16; ++j) {
                for (int i = 0; i <= 16; ++i) {
                    int X = x + i / 4, Y = y + j / 4;
                    int local = X % 16;
                    auto page = directory.at((X >> 12) + 4 * (Y >> 12));
                    auto block = page ? gpu.at(page + (Y % 4096) / 16 * 256 + (X % 4096) / 16) : 0u;
                    double result = 0;
                    if (block) {
                        auto row = [&](int offset) {
                            auto word = gpu.at(block + (Y % 16 + offset) * 6 + local / 3) >>
                                        (8 * (local % 3));
                            return std::lerp(double(word & 255u), double((word >> 8) & 255u),
                                             .25 * (i % 4));
                        };
                        result = std::lerp(row(0), row(1), .25 * (j % 4)) / 255.;
                    }
                    require(result == window.weight(i, j), "CPU/GPU support disagreement");
                    ++tested;
                    nonzero += result > 0.;
                }
            }
        }
    }
    require(nonzero > 10000 && nonzero < tested, "edge controls absent");
    std::printf("Cliff support · %zu fine vertices, %zu movable, exact packed weights\n", tested,
                nonzero);
}
