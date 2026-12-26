#pragma once
#include "crowns.hpp"
#include "survey.hpp"
#include "../../tools/survey-input.hpp"
#include <span>

// Offline derivation of canopy envelopes from © Kartverket 1 m DOM and DTM
// and modified Copernicus Sentinel data (2018). See research/crowns/README.md.
namespace treetops {
using fly::Crown;
constexpr int west = source::lidarX - source::oldX, south = source::lidarY - source::oldY;
constexpr int block = 256;
constexpr float sea = 34.05f;

struct Input {
    source::Canopy map;
    fly::Terrain field;
    fly::Survey colour;
    Input();

    float ndvi(int x, int y) const {
        constexpr int originX = source::N / 2 + west / 10;
        constexpr int originY = source::N / 2 + south / 10;
        auto code = colour.cells[1][originX + x / 10 + source::N * (originY + y / 10)];
        return ((code >> 4) & 15) / 15.f;
    }
};

inline bool withheld(int x, int y) {
    return (x + 3 * y) % 10 == 4;
}
enum class Method { fixed, adaptive, segmented, variable, envelope };
std::vector<Crown> detect(const Input &data, int x0, int y0, Method method, bool holdout = false);

inline int page(Crown c) {
    static_assert(west == 2800 && south == 1000);
    return int(fly::crownPageId(c));
}
} // namespace treetops
