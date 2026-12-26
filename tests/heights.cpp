#include "heights.hpp"
#include <cstdio>
#include <stdexcept>
using namespace fly;

int main() try {
    Heights values(gridArea);
    std::vector<uint8_t> bits(gridArea * 2);
    // Exercise every residual, including -32768 and modular wrap in both axes.
    uint32_t random = 7712919;
    for (int i = 0; i < gridArea; i++) {
        random = 1664525u * random + 1013904223u;
        uint16_t z = i < 65536 ? uint16_t(i) : uint16_t(random >> 16);
        bits[i] = uint8_t(z);
        bits[gridArea + i] = uint8_t(z >> 8);
    }
    restore(bits.data(), values.data());
    for (int i = 0; i < gridArea; i++) {
        int delta = values[i];
        if (i % gridSide) {
            delta -= values[i - 1];
        }
        if (i >= gridSide) {
            delta -= values[i - gridSide];
            if (i % gridSide) {
                delta += values[i - gridSide - 1];
            }
        }
        unsigned z = bits[i] + 256 * bits[i + gridArea];
        if (uint16_t(delta) != uint16_t((z & 1) ? -int(z / 2) - 1 : int(z / 2))) {
            return 1;
        }
    }
    auto island = loadHeights("assets/fjord.efh");
    if (altitude(island[0]) != -112 || altitude(island[gridArea - 1]) != -112) {
        return 2;
    }
    bool caught = false;
    try {
        (void)loadHeights("assets/SOURCES.md");
    } catch (const std::runtime_error &) {
        caught = true;
    }
    if (!caught) {
        return 3;
    }
    printf("Heights · %d exact arbitrary residuals · invalid header rejected\n", gridArea);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 4;
}
