#include "stamp.hpp"
#include "lakes.hpp"
#include "patches.hpp"
#include "survey.hpp"
#include <sys/resource.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
using namespace fly;

namespace {
using resident_lab::Mark;
}

int main(int argc, char **argv) try {
    if (argc < 4) {
        std::fprintf(stderr, "usage: resident-cost REPEATS COLUMNS FILE...\n");
        return 2;
    }
    int repeats = std::atoi(argv[1]);
    int columns = std::atoi(argv[2]);
    for (int r = 0; r < repeats; r++) {
        Mark clock;
        Terrain field;
        field.load({argv + 3, size_t(argc - 3)}, columns);
        clock.elapsed("terrain");
        Survey survey;
        survey.read(field);
        clock.elapsed("survey");
        Tiles patches;
        patches.build(field);
        clock.elapsed("patches");
        Lakes lakes;
        lakes.find(field);
        clock.elapsed("lakes");
        size_t accepted = 0;
        for (auto &b : lakes.bodies) {
            accepted += b.cells;
        }
        std::fprintf(stderr, "iter %d · %d × %d · %zu lakes · %zu samples · %.3f%%\n", r,
                     field.width, field.height, lakes.bodies.size(), accepted,
                     accepted * 100. / field.values.size());
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 3;
}
