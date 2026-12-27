#pragma once
#include "space.hpp"
#include <cstdint>
#include <span>
#include <vector>

namespace fly {
// Two projected sets of swept strokes in increasing station order.
// The GPU sees a conservative interval directory and edge equations.
std::vector<F4> prepareMarkings(std::span<const uint8_t> data);
} // namespace fly
