#pragma once
#include "farming.hpp"
#include "plots_data.hpp"

namespace farm {
struct Sample {
    V3 colour{};
    double coverage{};
};

inline Sample evaluate(const Fields &field, std::span<const Albedo> model, int x, int y) {
    int k = N * y + x;
    if (!field.confidence[k]) {
        return {};
    }
    int margin = std::min({x, y, N - x - 1, N - y - 1});
    if (margin < fly::plots::gutter * fly::plots::pitch) {
        return {};
    }
    int u = x / 10, v = y / 10;
    std::array<int, 9> roots{};
    std::array<Average, 9> estimates{};
    int count = 0;
    for (int j = v - 1; j <= v + 1; j++) {
        for (int i = u - 1; i <= u + 1; i++) {
            int sample = field.lookup[j * side + i];
            if (sample < 0) {
                continue;
            }
            auto &c = field.cores[sample];
            if (c.face != field.face[k] || !model[sample].mass) {
                continue;
            }
            int dx = 10 * i + 5 - x, dy = 10 * j + 5 - y;
            double radius = (dx - .5) * (dx - .5) + (dy - .5) * (dy - .5);
            if (radius >= 225.) {
                continue;
            }
            bool clear = true;
            int steps = std::max(std::abs(dx), std::abs(dy));
            for (int s = 1; s < steps; s++) {
                int m = k + (dy * s / steps) * N + (dx * s / steps);
                if (field.face[m] != c.face) {
                    clear = false;
                    break;
                }
            }
            if (!clear) {
                continue;
            }
            double kernel = 1. - radius / 225.;
            int n = 0;
            while (n < count && roots[n] != c.group) {
                ++n;
            }
            if (n == count) {
                roots[count++] = c.group;
            }
            estimates[n].add(model[sample].value, kernel * kernel * c.purity);
        }
    }
    Average area;
    double support = 0.;
    for (int n = 0; n < count; n++) {
        // Square accumulated label weights, preserving smooth interior
        // response and a sharper transition between competing fields.
        const auto &estimate = estimates[n];
        area.add(estimate.mean(), estimate.mass * estimate.mass);
        support += estimate.mass;
    }
    double mask = field.confidence[k] * (1. / 255.) * source::smooth(.025f, .38f, float(support)) *
                  source::smooth(fly::plots::gutter * fly::plots::pitch, 64, float(margin));
    return {area.mean() * mask, mask};
}

} // namespace farm
