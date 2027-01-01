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

    // One 10 m terrain cell with both shared edges, in quarter steps.
    // Decode the dictionary once for all trees in this cell.
    struct Stencil {
        std::array<uint16_t, 25> data;

        unsigned at(int u, int v) const { return data[u + 5 * v]; }
    };

    Stencil stencil(int i, int j) const {
        if (unsigned(i) >= 16384u || unsigned(j) >= 16384u) {
            return {};
        }
        Stencil result;
        int x = i * 4, y = j * 4;
        auto half = [&](unsigned base, unsigned k) {
            return uint16_t(words[base + k / 2] >> ((k & 1) * 16));
        };
        auto edge = [&](unsigned p, unsigned cell, unsigned dst, unsigned stride, unsigned bit) {
            unsigned lo = half(p ^ band, cell);
            unsigned offset = header + 2 * ((lo >> bit) & 63);
            for (unsigned k = 0; k < 4; ++k) {
                result.data[dst + k * stride] = half(offset, k);
            }
        };
        auto p = pageOffset(x, y);
        if (p & band) {
            unsigned key = (j & 3) * 4 + (i & 3);
            auto first = p ^ band;
            unsigned lo = half(first, key);
            unsigned hi = (words[first + 8 + key / 4] >> ((key & 3) * 8)) & 255;
            unsigned start = header + edgeWords + 5 * ((hi << 4) | (lo >> 12));
            edge(p, key, 0, 5, 6);
            edge(p, key, 0, 1, 0);
            for (unsigned v = 1; v <= 3; ++v) {
                for (unsigned u = 1; u <= 3; ++u) {
                    result.data[5 * v + u] = half(start, 3 * (v - 1) + u);
                }
            }
        } else if (p) {
            for (int v = 0; v < 4; ++v) {
                for (int u = 0; u < 4; ++u) {
                    result.data[5 * v + u] = half(p, ((y & 15) + v) * 16 + (x & 15) + u);
                }
            }
        } else if ((i & 3) != 3 && (j & 3) != 3) {
            return {};
        } else {
            result.data.fill(0);
        }

        // North and east are owned by adjacent cells. A neighbour can
        // live on a different page and even use a different encoding.
        auto right = (i & 3) == 3 ? pageOffset(x + 4, y) : p;
        auto top = (j & 3) == 3 ? pageOffset(x, y + 4) : p;
        if (right & band) {
            edge(right, (j & 3) * 4 + ((i + 1) & 3), 4, 5, 6);
            // at() takes a corner's blend code from its horizontal edge.
            result.data[4] = uint16_t(at(x + 4, y));
        } else {
            for (int k = 0; k < 4; ++k) {
                result.data[4 + 5 * k] = uint16_t(at(x + 4, y + k));
            }
        }
        if (top & band) {
            edge(top, ((j + 1) & 3) * 4 + (i & 3), 20, 1, 0);
        } else {
            for (int k = 0; k < 4; ++k) {
                result.data[20 + k] = uint16_t(at(x + k, y + 4));
            }
        }
        result.data[24] = uint16_t(at(x + 4, y + 4));
        return result;
    }
};
} // namespace fly
