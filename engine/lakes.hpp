#pragma once
#include "terrain.hpp"
#include "camera.hpp"

namespace fly {
// Flood labels are used for materials and selection of the closest lake
// reflection. Height and collision still come from the same DTM surface.
struct Lake {
    Point centre;
    V3 half;
    int cells{};
};

struct Lakes {
    std::vector<uint8_t> water;
    std::vector<Lake> bodies;
    void find(const Terrain &field);
};

struct Plane {
    double level{}, weight{};
};

Plane mirrorView(std::span<const Lake> lakes, const Camera &camera, double aspect);
inline Plane mirrorPlane(std::span<const Lake> lakes, const Camera &camera) {
    return mirrorView(lakes, camera, 16. / 9.);
}
} // namespace fly
