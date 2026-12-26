#pragma once
#include "lettering.hpp"

namespace fly::wyvern {
// Independent area masks. Red and white share the seat marking. Blue
// and alpha contain separate rows of monochrome service inscriptions.
struct Stencil {
    static constexpr int width = 512, levels = 7;

    struct Ink {
        uint8_t red, white, blue, alpha;
    };

    std::vector<Ink> atlas;
    explicit Stencil(const Lettering &type);
};
} // namespace fly::wyvern
