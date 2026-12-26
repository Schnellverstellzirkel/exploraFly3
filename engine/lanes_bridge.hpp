#pragma once
#include "terrain.hpp"
#include "villages_geometry.hpp"

namespace fly::lanes {
// Surveyed spans and their embankments. Generate once when loading terrain.
std::vector<village::Structure> bridges(const Terrain &field);
} // namespace fly::lanes
