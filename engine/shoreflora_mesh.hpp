#pragma once
#include "space.hpp"
#include <array>
#include <cstdint>

namespace fly::shore {
inline constexpr int shapes = 128;
inline constexpr int shapeVertices = 24;
inline constexpr int shapeIndices = 132;
inline constexpr int shapePlanes = 14;

// The six principal cuts leave four-sided faces. The eight cross-cuts
// share six edges each. A single cyclic order serves every instance,
// including the exact half-spaces used by contact and solar visibility.
struct FractureFace {
    int count;
    std::array<int, 6> corner;
};

inline constexpr auto fractureFaces = [] {
    std::array<FractureFace, shapePlanes> f{};
    for (int i = 0; i < 6; ++i) {
        int a = 4 * i;
        f[i] = {4, {a + 1, a + 3, a, a + 2}};
        if (!(i & 1)) {
            std::reverse(f[i].corner.begin(), f[i].corner.begin() + 4);
        }
    }
    for (int m = 0; m < 8; ++m) {
        // A corner belongs to a principal plane and the two cross-cuts
        // sharing the signs of this axis and one neighbouring axis.
        auto vertex = [m](int i, int j) {
            return 8 * i + 4 * ((m >> i) & 1) + (j == (i + 1) % 3 ? 0 : 2) + ((m >> j) & 1);
        };
        auto &q = f[6 + m];
        q = {6, {vertex(0, 1), vertex(1, 0), vertex(1, 2),
                 vertex(2, 1), vertex(2, 0), vertex(0, 2)}};
        if (!((m ^ (m >> 1) ^ (m >> 2)) & 1)) {
            std::reverse(q.corner.begin(), q.corner.end());
        }
        // Give every face its own provoking vertex. The two opposite
        // diagonal cuts would otherwise reuse the ±X fan centres.
        if (m == 0 || m == 7) {
            std::rotate(q.corner.begin(), q.corner.begin() + 1, q.corner.end());
        }
    }
    return f;
}();

inline constexpr auto fractureCuts = [] {
    std::array<std::array<int, 3>, shapeVertices> cuts{};
    int counts[shapeVertices]{};
    for (int k = 0; k < shapePlanes; ++k) {
        auto &f = fractureFaces[k];
        for (int j = 0; j < f.count; ++j) {
            int v = f.corner[j];
            cuts[v][counts[v]++] = k;
        }
    }
    return cuts;
}();

inline constexpr auto fractureEdges = [] {
    std::array<std::array<int, 2>, shapePlanes + shapeVertices - 2> edges{};
    int index = 0;
    for (auto &f : fractureFaces) {
        for (int j = 0; j < f.count; ++j) {
            int a = f.corner[j], b = f.corner[(j + 1) % f.count];
            if (a < b) {
                edges[index++] = {a, b};
            }
        }
    }
    return edges;
}();

struct ShapeVertex {
    uint32_t xy, zWidth, normal, neighbours;
};

struct Library {
    std::array<ShapeVertex, shapes * shapeVertices> vertices;
    std::array<F4, shapes * shapePlanes> planes;
    std::array<F4, shapes * 2> bounds;
    std::array<uint16_t, shapeIndices> indices;
};

Library fractures();
} // namespace fly::shore
