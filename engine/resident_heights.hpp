#pragma once
#include "heights.hpp"
#include <span>

namespace fly::resident {
// Validates the rectangular layout. Null tiles stay at code zero.
Heights loadAtlas(std::span<const char *const> paths, int columns);
} // namespace fly::resident
