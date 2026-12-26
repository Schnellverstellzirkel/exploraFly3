#pragma once
#include <cstdint>
#include <vector>

namespace fly::wyvern {
struct Twill {
    static constexpr int width = 256, levels = 9;
    std::vector<uint8_t> atlas;
    Twill();
};
} // namespace fly::wyvern
