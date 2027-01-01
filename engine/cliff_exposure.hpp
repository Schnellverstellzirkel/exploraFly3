#pragma once
#include "terrain.hpp"

namespace fly {
struct Survey;
struct ContactLakes;

namespace joint {
// Three rows of three weights on a 20 m lattice, spanning a single
// 40 m terrain patch. The four edges are shared by construction.
struct Window {
    uint32_t row[3];

    explicit operator bool() const { return (row[0] | row[1] | row[2]) != 0; }

    // x, y are local indices on the 2.5 m fine grid, including index 16.
    double weight(int x, int y) const {
        int i = std::min(x / 8, 1), j = std::min(y / 8, 1);
        auto pair = [&](unsigned s) {
            unsigned a = row[s] >> (8 * i);
            return int(a & 255) * (8 - (x - 8 * i)) + int((a >> 8) & 255) * (x - 8 * i);
        };
        return (pair(j) * (8 - (y - 8 * j)) + pair(j + 1) * (y - 8 * j)) / (64. * 255.);
    }
};
static_assert(sizeof(Window) == 12);

struct Charts;

struct Exposure {
    // Shared by rendering and swept contact. The atlas has static storage.
    const Charts *charts{};
    V3 gain{1.04f, .214f, .061f};

    static constexpr int side = gridSide / 2;
    static constexpr int stride = side + 1;
    std::array<std::vector<uint8_t>, 16> grid;

    // Row and column are whole DEM cell indices at a 40 m corner.
    Window at(int x, int y) const {
        if (unsigned(x) >= 4 * gridSide || unsigned(y) >= 4 * gridSide) {
            return {};
        }
        auto &data = grid[(x / gridSide) + 4 * (y / gridSide)];
        if (data.empty()) {
            return {};
        }
        auto code = data.data() + (x % gridSide) / 2 + (y % gridSide) / 2 * stride;
        auto get = [code](int n) {
            auto p = code + n * stride;
            return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16);
        };
        return {{get(0), get(1), get(2)}};
    }

    void pack(std::vector<uint32_t> &, std::array<uint32_t, 16> &) const;
    bool build(const Terrain &, const Survey *, const ContactLakes *);
};
} // namespace joint
} // namespace fly
