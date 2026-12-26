#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace fly {
// IDs agree with scene.glsl. Unknown/imported regions use the fjord climate.
enum class Region : uint8_t { fjord, olden, skye, dunes, canyon, tundra, sea = 255 };
inline constexpr std::array<std::string_view, 6> filenames{"fjord.efh", "olden.efh",  "skye.efh",
                                                           "dunes.efh", "canyon.efh", "tundra.efh"};

constexpr Region regionOf(std::string_view path) {
    auto leaf = path.substr(path.find_last_of("/\\") + 1);
    for (unsigned i = 1; i < filenames.size(); ++i) {
        if (leaf == filenames[i]) {
            return Region(i);
        }
    }
    return Region::fjord;
}

// The atlas is at most four rows of four regions. Packed in std140 uvec4.
struct Regions {
    std::array<uint32_t, 4> rows{};

    void set(unsigned x, unsigned y, Region region) {
        auto shift = x * 8;
        rows[y] = (rows[y] & ~(255u << shift)) | (uint32_t(region) << shift);
    }

    Region at(unsigned x, unsigned y) const {
        return x < 4 && y < 4 ? Region(uint8_t(rows[y] >> (8 * x))) : Region::fjord;
    }
};

static_assert(sizeof(Regions) == 16);
} // namespace fly
