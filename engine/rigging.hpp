#pragma once
#include "loft.hpp"

namespace fly::wyvern {
// With analytical coverage the thin shaft follows b.inside in a separate
// draw. The physical version is available for supersampled comparisons.
void rigging(Builder &b, bool prefiltered = false);
inline constexpr uint32_t riggingIndices = 36;
void riggingGlass(Builder &b);
} // namespace fly::wyvern
