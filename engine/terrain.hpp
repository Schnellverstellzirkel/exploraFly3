#pragma once
#include "space.hpp"
#include "grade.hpp"
#include "regions.hpp"
#include <span>
#include <string>

namespace fly {
// The atlas origin is the centre of its southwest sample. Grid rows run north.
struct Terrain {
    Heights values;
    int width{}, height{};
    Point origin{};
    Regions regions;
    Grades grades;
    // Alternate single-region survey. It shares the fjord climate but
    // cannot use the standard islands' roads, buildings or forest data.
    std::string surveyPath;
    void load(std::span<const char *const> paths, int columns, Point southwestCentre = {});
    void loadSurvey(const char *heightPath, Point centre = {});
    void loadFjord();
    double elevation(double x, double y) const;

    double ground(Point p) const { return std::max(0., elevation(p.x, p.y)); }

    V3 gradient(double x, double y, double radius = gridStep) const;
};

// xy anchor snaps to a whole sample. Eye XY stays within half a sample.
// Unit conversion and ample high bits for long trips happen on the CPU.
struct GridFrame {
    F4 anchor; // xy in sample units, zw inverse dimensions
    F4 eye;    // xy relative to anchor in m, z absolute altitude, w grid step
};

GridFrame relativeGrid(const Terrain &terrain, Point eye);
} // namespace fly
