#pragma once
#include "heights.hpp"
#include <array>
#include <span>
#include <string_view>

namespace fly {
// Earthworks and local relief on a 2.5 m lattice. Occupied 40 m patches have
// payloads. Tile bases use the same 4 x 4 address space as Regions.
struct Grades {
    static constexpr unsigned header = 16, directory = 1024 * 1024, block = 128;
    // The top bit selects a 40 m page of sixteen 3-byte survey codes.
    // Codes reference one dictionary shared by every participating tile.
    static constexpr unsigned band = 1u << 31, bandWords = 12;
    static constexpr unsigned edgeWords = 64 * 2, bookWords = edgeWords + 4096 * 5;
    std::vector<uint32_t> words;
    std::array<uint32_t, header>
        transport{}; // Address of the first word after each set of road pages.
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
        unsigned tile = words[(y >> 14) * 4 + (x >> 14)];
        if (!tile) {
            return 0;
        }
        return words[tile + ((y >> 4) & 1023) * 1024 + ((x >> 4) & 1023)];
    }

    unsigned at(int x, int y) const {
        auto page = pageOffset(x, y);
        if (!page) {
            return 0;
        }
        auto half = [&](unsigned base, unsigned k) {
            return (words[base + k / 2] >> ((k & 1) * 16)) & 65535u;
        };
        if ((page & band) == 0) {
            return half(page, (y & 15) * 16 + (x & 15));
        }
        page ^= band;
        unsigned cell = (y & 12) + ((x >> 2) & 3);
        unsigned lo = half(page, cell);
        unsigned u = x & 3, v = y & 3;
        // An edge belongs to its eastern or northern neighbour. Slot zero
        // in each row is the unmodified host anchor with its blend weight.
        if (!u || !v) {
            unsigned code = (v ? lo >> 6 : lo) & 63;
            return half(header + 2 * code, u + v);
        }
        unsigned hi = (words[page + 8 + cell / 4] >> ((cell & 3) * 8)) & 255;
        unsigned code = (hi << 4) | (lo >> 12);
        return half(header + edgeWords + 5 * code, 3 * (v - 1) + u);
    }
};
} // namespace fly
