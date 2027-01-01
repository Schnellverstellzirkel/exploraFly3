#pragma once
#include "terrain.hpp"
#include <cstring>

namespace fly {
struct Survey;
struct ContactLakes;

namespace joint {
// The root lattice follows the DEM at 10 m. A 40 m terrain patch
// touches five rows of five controls, including shared edge controls.
// The backing store is immutable for the life of a collision query.
struct Window {
    static constexpr int stride = gridSide + 1;
    const uint8_t *base{};

    explicit operator bool() const {
        if (!base) {
            return false;
        }
        uint32_t any = 0;
        for (int j = 0; j < 5; ++j) {
            uint32_t quad;
            auto p = base + j * stride;
            std::memcpy(&quad, p, sizeof quad);
            any |= quad | p[4];
        }
        return any != 0;
    }

    // x, y are local indices on the 2.5 m fine grid, including index 16.
    double weight(int x, int y) const {
        if (!base) {
            return 0.;
        }
        int i = std::min(3, x / 4), j = std::min(3, y / 4);
        int a = x - 4 * i, b = y - 4 * j;
        auto pair = [&](int k) {
            auto p = base + k * stride + i;
            return p[0] * (4 - a) + p[1] * a;
        };
        return (pair(j) * (4 - b) + pair(j + 1) * b) / (16. * 255.);
    }
};

struct Charts;

struct Exposure {
    // Shared by rendering and swept contact. The atlas has static storage.
    const Charts *charts{};
    V3 gain{1.04f, .214f, .061f};

    static constexpr int side = gridSide;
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
        return {data.data() + (x % gridSide) + (y % gridSide) * stride};
    }

    // Addresses refer to the final two-part upload. Only the tail is materialized here.
    void pack(std::vector<uint32_t> &, std::array<uint32_t, 16> &, uint32_t base) const;
    bool build(const Terrain &, const Survey *, const ContactLakes *);
};
} // namespace joint
} // namespace fly
