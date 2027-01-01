// Sample the free-flight runtime's host terrain on either side of the
// survey upgrade. Both calls keep the same roads, rock pages and water.
#include "erosion.hpp"
#include "lakes.hpp"
#include <cstdio>
#include <stdexcept>
#include <cstdlib>

int main(int argc, char **argv) try {
    using namespace fly;
    if (argc != 4) {
        throw std::invalid_argument("band-grid asset east north");
    }
    const char *path = argv[1];
    int x = 4 * (2048 + std::atoi(argv[2]) / 10);
    int y = 4 * (2048 + std::atoi(argv[3]) / 10);
    constexpr int radius = 144;
    for (auto k : {x, y}) {
        if (k < radius + 8 || k + radius + 8 >= 4 * gridSide) {
            throw std::out_of_range("Outside survey");
        }
    }
    Terrain field;
    field.load({&path, 1}, 1);
    Lakes lakes;
    lakes.find(field);

    auto write = [&]() {
        for (int j = y - radius; j <= y + radius; j++) {
            float row[2 * radius + 1];
            for (int i = x - radius; i <= x + radius; i++) {
                auto cell = erosion::detail::read(field, i / 4, j / 4, 0., lakes.water);
                row[i - x + radius] = float(cell.sample(.25 * (i % 4), .25 * (j % 4)));
            }
            if (std::fwrite(row, sizeof row, 1, stdout) != 1) {
                throw std::runtime_error("Write failed");
            }
        }
    };
    write();
    auto &data = field.grades.words;
    if (data.empty() || data.front() == 0) {
        throw std::runtime_error("Need a Norwegian island");
    }
    for (unsigned i = 0; i < Grades::directory; ++i) {
        auto &addr = data[data.front() + i];
        if (addr & Grades::band) {
            addr = 0;
        }
    }
    write();
    return 0;
} catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
