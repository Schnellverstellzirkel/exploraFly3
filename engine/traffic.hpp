#pragma once
#include "roadway.hpp"
#include <array>
#include <optional>

namespace fly {
struct HeightMesh;

struct Vehicle {
    enum Body { sedan, pickup, wagon, compact, van, types };
    struct Dimensions {
        double halfWidth, halfLength, height, belt, halfBase, radius, cabinBack, cabinFront;
    };
    static constexpr Dimensions size[types] = {{.91, 2.36, 1.48, .91, 1.39, .326, -1.60, 1.15},
                                               {1.01, 2.91, 1.92, 1.18, 1.80, .38, -.95, 1.46},
                                               {.957, 2.52, 1.93, 1.12, 1.48, .36, -2.31, 1.27},
                                               {.97, 2.49, 2.28, 1.14, 1.52, .33, -2.35, 1.91},
                                               {1.04, 2.88, 2.80, 1.29, 1.78, .37, -2.77, 2.27}};
    Body type;
    bool crewCab;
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
    static constexpr int laneCount = 4, perLane = 6, parkedCapacity = 215;
    static constexpr int capacity = laneCount * perLane + parkedCapacity;
    std::array<Lane, laneCount> lanes{};
    std::span<const Vehicle> parked() const { return stationary; }

    void build(const RoadNetwork &roads, const HeightMesh &ground);
    std::optional<Vehicle> sample(const Lane &lane, int driver, double seconds,
                                  const HeightMesh &ground, std::span<const RoadSpan> decks) const;

  private:
    std::vector<Vehicle> stationary;
};
} // namespace fly
