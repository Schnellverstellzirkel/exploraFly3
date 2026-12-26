#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace fly::plots {
#include "../shaders/plots_layout.glsl"

using Pixel = std::array<uint8_t, 4>;
inline constexpr int extent = 4096;
inline constexpr int pitch = plotPitch;
inline constexpr int levels = plotLevels;
inline constexpr int gutter = plotGutter;
inline constexpr int width = plotWidth;
inline constexpr int height = plotHeight;
inline constexpr double reflectanceRange = .2;

struct Chart {
    int x, y, w, h, offset;

    constexpr bool contains(int i, int j, int mip) const {
        return i >= (x >> mip) && j >= (y >> mip) && i < ((x + w) >> mip) && j < ((y + h) >> mip);
    }
};

inline constexpr std::array<Chart, 2> charts{
    {{plotWestX, plotWestY, plotWestW, plotWestH, plotWestOffset},
     {plotEastX, plotEastY, plotEastW, plotEastH, 0}}};
static_assert([] {
    for (auto c : charts) {
        if ((c.x | c.y | c.w | c.h | c.offset) % gutter || c.h > height || c.w + c.offset > width ||
            c.x + c.w > extent / pitch || c.y + c.h > extent / pitch) {
            return false;
        }
    }
    return plotWestX + plotWestW < plotEastX && plotWestOffset >= plotEastW + gutter;
}());

inline constexpr int mipOffset(int level) {
    int start = 0;
    for (int k = 0; k < level; ++k) {
        start += (width >> k) * (height >> k);
    }
    return start;
}

inline constexpr int texelCount = mipOffset(levels);
inline constexpr std::array<uint8_t, 16> signature{'E',
                                                   'F',
                                                   'P',
                                                   2,
                                                   pitch,
                                                   levels,
                                                   uint8_t(width),
                                                   uint8_t(width >> 8),
                                                   uint8_t(height),
                                                   uint8_t(height >> 8),
                                                   plotWestX / gutter,
                                                   plotWestY / gutter,
                                                   plotWestW / gutter,
                                                   plotWestH / gutter,
                                                   plotEastX / gutter,
                                                   plotEastY / gutter};

struct Atlas {
    std::array<uint8_t, 16> header;
    std::array<Pixel, texelCount> texels;
};

static_assert(sizeof(Atlas) == signature.size() + 4 * texelCount);
std::unique_ptr<Atlas> decode(std::span<const char> packed);
std::unique_ptr<Atlas> read(const char *path);
} // namespace fly::plots
