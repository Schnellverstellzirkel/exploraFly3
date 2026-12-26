#pragma once
#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

namespace fly::deck {
inline constexpr int maxBodyCap = 36;
inline constexpr std::string_view guideTitle = "Flight controls";

struct Glyph {
    uint16_t x, y, width;
};

struct Face {
    int cap{}, height{};
    // Printable ASCII, degree, copyright, middle dot.
    std::array<Glyph, 98> glyphs{};
    Glyph next(std::string_view &text) const;
    int width(std::string_view text) const;
};

struct Type {
    static constexpr int pitch = 1024;
    static constexpr std::array sizes{7, 8, 10, 12, 14, 16, 18, 21, 24, 28, 32, 36, 42, 48};
    std::array<Face, sizes.size()> faces;
    std::vector<uint8_t> rasterize();
    const Face &atMost(int cap) const;
};
} // namespace fly::deck
