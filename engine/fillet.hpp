#pragma once
#include "space.hpp"
#include <cassert>
#include <array>

namespace fly {
// Rounded stock in metres. The surface point is the Minkowski sum of
// the core and the ball in the support direction n. All six patches
// evaluate shared vertices in the same order, including at the corners.
struct Fillet {
    V3 centre;
    Axes axes;
    V3 half;
    double radius;

    struct Sample {
        V3 position, normal, local;
    };

    template <int steps = 1> void surface(auto emit) const {
        static_assert(steps > 0);
        assert(radius > 0. && radius < std::min({half.x, half.y, half.z}));
        V3 core = half - V3{radius, radius, radius};
        constexpr int end = steps * 2 + 1;
        auto at = [&](int side, int sign, int u, int v) {
            std::array<int, 3> coord;
            coord[side] = sign > 0 ? end : 0;
            coord[(side + 1) % 3] = u;
            coord[(side + 2) % 3] = v;
            auto corner = [](int x) { return x <= steps ? -1. : 1.; };
            auto face = [](int x) { return double(x - steps - (x > steps)); };
            auto [i, j, k] = coord;
            V3 n = unit({face(i), face(j), face(k)});
            V3 p = hadamard(core, {corner(i), corner(j), corner(k)}) + radius * n;
            return Sample{centre + axes.world(p), axes.world(n), p};
        };
        for (int side = 0; side < 3; ++side) {
            for (int sign : {-1, 1}) {
                for (int v = 0; v < end; ++v) {
                    auto a = at(side, sign, 0, v), d = at(side, sign, 0, v + 1);
                    for (int u = 1; u <= end; u++) {
                        auto b = at(side, sign, u, v), c = at(side, sign, u, v + 1);
                        if (sign > 0) {
                            emit(a, b, c, d);
                        } else {
                            emit(a, d, c, b);
                        }
                        a = b;
                        d = c;
                    }
                }
            }
        }
    }
};
} // namespace fly
