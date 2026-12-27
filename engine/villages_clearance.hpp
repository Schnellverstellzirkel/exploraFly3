#pragma once
#include "villages_data.hpp"
#include <span>
#include <vector>

namespace fly::village {
// Dimensions in metres, centre relative to island centre, angle CCW from east.
// Flags reserve a roof (0), entrance (1), separate structure (2),
// a service building with a vehicle door along its positive axis (3),
// or a drive with semicircular end caps (4). A drive length measures
// its centreline. Its width is the complete disturbed strip.
struct Enclosure {
    double x, y, angle, length, width;
    int flag = 2, region = 1;
};

void enclose(std::vector<Enclosure> &boxes, const Roof &roof, int region);
std::vector<uint32_t> makeClearance(std::span<const Enclosure> boxes);

// Island metres from the southwest sample, as in villageClearance in GLSL.
// Negative inside a footprint. Saturates at 8 m outside.
double clearance(std::span<const uint32_t> table, int region, double x, double y);
} // namespace fly::village
