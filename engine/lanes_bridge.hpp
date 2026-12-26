#pragma once
#include "terrain.hpp"
#include "villages_geometry.hpp"

namespace fly::lanes {
// Surveyed spans and their embankments. Generate once when loading terrain.
std::vector<village::Structure> bridges(const Terrain &field);
// Include surveyed roadside structures in the same static settlement pass.
std::vector<village::Structure> structures(const Terrain &field);
} // namespace fly::lanes
