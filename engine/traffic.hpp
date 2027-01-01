#pragma once
#include "roadway.hpp"
#include <array>
#include <optional>

namespace fly {
struct HeightMesh;

struct Vehicle {
    enum Body { sedan, pickup, van, types };
    struct Dimensions {
        double halfWidth, halfLength, height, belt, halfBase, radius, cabinBack, cabinFront;
    };
    static constexpr Dimensions size[types] = {{.91, 2.36, 1.48, .91, 1.39, .326, -1.60, 1.15},
                                               {1.01, 2.91, 1.92, 1.18, 1.80, .38, -.95, 1.46},
                                               {1.04, 3.03, 2.82, 1.29, 1.88, .37, -2.96, 2.49}};
    Body type;
    V3 paint;
    Point origin;
    Axes axes;
    double roll;  // wheel rotation
    double twist; // opposite spring displacements on diagonal wheels
};

struct Traffic {
    struct Node {
        Point centre;
        V3 tangent;
        double station;
    };
    struct Lane {
        std::vector<Node> path;
        double start, speed;
        Vehicle::Body lead;
        int fleet;
    };
    std::array<Lane, 4> lanes{};
    static constexpr int perLane = 6;

    void build(const RoadNetwork &roads);
    std::optional<Vehicle> sample(const Lane &lane, int driver, double seconds,
                                  const HeightMesh &ground, std::span<const RoadSpan> decks) const;
};
} // namespace fly
