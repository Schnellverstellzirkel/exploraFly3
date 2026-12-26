#pragma once
#include <cstdint>
#include <vector>

namespace fly {
constexpr int gridSide = 4096, gridArea = gridSide * gridSide;
constexpr double gridStep = 10., regionWidth = gridSide * gridStep;

constexpr double altitude(uint16_t code) {
    return code / 16. - 128.;
}

using Heights = std::vector<uint16_t>;
void restore(const uint8_t *src, uint16_t *dst);
Heights loadHeights(const char *path);
} // namespace fly
