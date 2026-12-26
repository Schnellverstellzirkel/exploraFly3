#pragma once
#include "gpu.hpp"

namespace fly {
struct Renderer;

// With the renderer's frames drained and before recording new work.
// Skip minimized windows and unchanged extents without touching temporal state.
void resizeRenderer(Renderer &renderer, const Gpu &gpu, VkExtent2D size);
} // namespace fly
