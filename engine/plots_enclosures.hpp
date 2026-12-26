#pragma once
#include "villages_clearance.hpp"
#include <array>

namespace fly::plots {
// Generated from the same NIBIO and Kartverket inputs as the fence survey.
// Regenerate using research/plots/facilities.py. See research/plots/FARMS.md.
struct BaleStack {
    double x, y, angle;
    int columns, rows;
};

inline constexpr double interval = 1.34;
inline constexpr std::array<BaleStack, 3> stacks{{
    {5560.375, 3950.9375, 1.164579039403, 7, 2},
    {5464.9375, 3803.1875, 3.080616917271, 4, 2},
    {5607.1875, 4097.75, 1.988518470096, 5, 2},
}};

inline std::span<const village::Enclosure> enclosures() {
    static constexpr auto bounds = [] {
        std::array<village::Enclosure, stacks.size()> result{};
        for (std::size_t i = 0; i < stacks.size(); ++i) {
            const auto &s = stacks[i];
            result[i] = {s.x, s.y, s.angle, s.columns * interval + .35,
                         s.rows * interval + .35, 2, 1};
        }
        return result;
    }();
    return bounds;
}
} // namespace fly::plots
