#pragma once
#include "heights.hpp"
#include <array>
#include <span>
#include <string_view>

namespace fly {
// Earthworks and local relief on a 2.5 m lattice. Occupied 40 m patches have
// payloads. Tile bases use the same 4 x 4 address space as Regions.
struct Grades {
    static constexpr unsigned header = 16, directory = 1024 * 1024 / 2, block = 128;
    std::vector<uint32_t> words;
    std::array<uint16_t, header> transport{}; // Highest 1-based road page in each tile.
    void read(std::string_view path, unsigned x, unsigned y, Heights &ground, int pitch);

    std::span<const uint32_t> payload() const {
        static constexpr uint32_t empty[header]{};
        return words.empty() ? std::span<const uint32_t>(empty) : std::span<const uint32_t>(words);
    }

    bool active(int x, int y) const {
        return !words.empty() && words[((y >> 12) & 3) * 4 + ((x >> 12) & 3)] != 0;
    }

    // Page presence is independent of any one height sample. A sparse
    // cut can miss the centre of its 40 m block entirely.
    unsigned pageOffset(int x, int y) const {
        if (unsigned(x) >= 65536u || unsigned(y) >= 65536u || words.empty()) {
            return 0;
        }
        auto half = [&](unsigned base, unsigned k) {
            return (words[base + k / 2] >> ((k & 1) * 16)) & 65535u;
        };
        unsigned tile = words[(y >> 14) * 4 + (x >> 14)];
        if (!tile) {
            return 0;
        }
        unsigned page = half(tile, ((y >> 4) & 1023) * 1024 + ((x >> 4) & 1023));
        return page ? tile + directory + (page - 1) * block : 0;
    }

    unsigned at(int x, int y) const {
        auto page = pageOffset(x, y);
        if (!page) {
            return 0;
        }
        unsigned k = (y & 15) * 16 + (x & 15);
        return (words[page + k / 2] >> ((k & 1) * 16)) & 65535u;
    }
};
} // namespace fly
