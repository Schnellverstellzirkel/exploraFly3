#pragma once
#include "gpu.hpp"

namespace fly {
void savePng(const char *path, VkExtent2D size, const Buffer &rgba);
}
