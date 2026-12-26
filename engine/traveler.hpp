#pragma once
#include "pass.hpp"
#include "space.hpp"
#include <vector>

namespace fly::traveler {
// Cabin dimensions are in the local basis of the reference head pose.
// At draw time, these vertices follow the airframe, independently of the lens.
struct Vertex {
    F4 point, normal, coordinates;
};

std::vector<Vertex> interior();
} // namespace fly::traveler
