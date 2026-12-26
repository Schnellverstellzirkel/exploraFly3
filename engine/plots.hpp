#pragma once
#include "gpu.hpp"
#include "terrain.hpp"

namespace fly {
// Immutable managed pasture reflectance. Empty atlas regions bind a
// one-texel fallback and never load the survey.
void loadPlots(const Gpu &gpu, Image &image, const Terrain &field,
               const char *path = "assets/olden.plots.v2.zst");
} // namespace fly
