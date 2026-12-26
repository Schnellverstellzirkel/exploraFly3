#pragma once
#include "lakes.hpp"

namespace fly::resident {
struct Run {
    int y, left, right; // right is exclusive
};

struct Runs {
    std::vector<Run> spans;
    void find(const Terrain &field, std::vector<Lake> &bodies);
    void mask(int width, int height, std::vector<uint8_t> &water) const;
};

void addRun(uint8_t *row, int width, int left, int right, int dy);
} // namespace fly::resident
