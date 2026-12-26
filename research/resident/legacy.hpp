#pragma once
#include "lakes.hpp"

// Reference algorithm retained for byte-level and timings comparisons.
// Flood by individual cell, then scatter a 5 × 5 kernel per accepted point.
namespace resident_lab {
inline void reference(fly::Lakes &out, const fly::Terrain &field, bool applySurvey = true) {
    using namespace fly;
    auto &water = out.water;
    auto &bodies = out.bodies;
    const int w = field.width, h = field.height;
    const auto *v = field.values.data();
    water.assign(field.values.size(), 0);
    bodies.clear();
    if (applySurvey) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; x += gridSide) {
                Region r = field.regions.at(x / gridSide, y / gridSide);
                if (r == Region::sea || r == Region::dunes || r == Region::canyon) {
                    std::fill_n(water.data() + y * w + x, std::min(gridSide, w - x), 1);
                }
            }
        }
    }
    std::vector<int> queue, accepted;
    for (int y = 2; y < h - 2; y++) {
        for (int x = 2; x < w - 2; x++) {
            int id = y * w + x;
            int code = v[id];
            if (code <= 2048 || water[id] != 0 || v[id + 1] != code || v[id - 1] != code ||
                v[id - w] != code || v[id + w] != code || v[id - 2 * w] != code ||
                v[id + 2 * w] != code) {
                continue;
            }
            // Flat seeds on the original quantized height field, not the
            // derived gradient. Grow into very small survey differences.
            queue.clear();
            queue.push_back(id);
            water[id] = 1;
            int x0 = x, y0 = y, x1 = x, y1 = y;
            auto visit = [&](int i) {
                if (!water[i] && std::abs(v[i] - code) <= 3) {
                    water[i] = 1;
                    queue.push_back(i);
                }
            };
            for (size_t j = 0; j < queue.size(); j++) {
                int i = queue[j], u = i % w, t = i / w;
                x0 = std::min(x0, u);
                x1 = std::max(x1, u);
                y0 = std::min(y0, t);
                y1 = std::max(y1, t);
                if (u > 0) {
                    visit(i - 1);
                }
                if (u + 1 < w) {
                    visit(i + 1);
                }
                if (t > 0) {
                    visit(i - w);
                }
                if (t + 1 < h) {
                    visit(i + w);
                }
            }
            if (queue.size() < 256 || x1 - x0 < 5 || y1 - y0 < 5) {
                continue;
            }
            auto levelCore = [&](int p) {
                if (p % w < 1 || p % w >= w - 1 || p / w < 1 || p / w >= h - 1) {
                    return false;
                }
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (v[p + dx + dy * w] != v[p]) {
                            return false;
                        }
                    }
                }
                return true;
            };
            if (std::none_of(queue.begin(), queue.end(), levelCore)) {
                continue;
            }
            accepted.insert(accepted.end(), queue.begin(), queue.end());
            bodies.push_back({field.origin + V3{(x0 + x1) * gridStep * .5,
                                                (y0 + y1) * gridStep * .5, altitude(code)},
                              {(x1 - x0 + 1) * gridStep * .5, (y1 - y0 + 1) * gridStep * .5, 0},
                              int(queue.size())});
        }
    }
    // Scatter a 5x5 binomial kernel only where the flood found water.
    // 256 - 1 lets complete coverage fit into an 8-bit value exactly.
    std::fill(water.begin(), water.end(), 0);
    constexpr int k[] = {1, 4, 6, 4, 1};
    for (int id : accepted) {
        int x = id % w, y = id / w;
        for (int j = std::max(-2, -y); j <= std::min(2, h - 1 - y); j++) {
            for (int i = std::max(-2, -x); i <= std::min(2, w - 1 - x); i++) {
                water[id + j * w + i] += k[i + 2] * k[j + 2] - (i == 0 && j == 0);
            }
        }
    }
}

} // namespace resident_lab
