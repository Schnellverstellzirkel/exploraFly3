#pragma once
#include "camera.hpp"
#include <cstdint>
#include <span>
#include <vector>

namespace fly {
// In metres, in the same frame as the graded terrain. The surveyed
// slab has an independent plane over the river bed.
struct RoadSpan {
    float x, y, u, v, halfLength, halfWidth, z, grade, crossfall;
    double elevation(double x, double y, double below) const;
};

struct RoadPoint {
    float x, y, radius;
};

struct RoadLine {
    uint32_t type;
    std::vector<RoadPoint> nodes;
};

struct RoadNetwork {
    static constexpr int side = 256;
    static constexpr float reach = 6;
    F4 area;
    std::vector<RoadLine> lines;
    std::vector<RoadSpan> decks;
    RoadNetwork(std::span<const uint8_t> data, F4 domain);

    // Flat cell headers, a compact list per cell and then the primitives.
    // Addresses in every table count uint32_t words from the same base.
    std::vector<uint32_t> grid() const;
    std::vector<F4> contacts() const;
};
} // namespace fly
