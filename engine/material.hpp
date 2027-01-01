#pragma once
#include "gpu.hpp"

namespace fly {
void loadMaterial(const Gpu &gpu, Image &target, const char *path, uint32_t layers = 1);
}
