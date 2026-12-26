#pragma once
#include "plots_data.hpp"
#include <algorithm>
#include <cmath>

namespace farm::reference {
using namespace fly::plots;
using Quad = std::array<double, 4>;

// Address a world-grid texel in the packed chart at a given mip. This
// reference never clamps across a chart boundary or uses its gutter.
inline Pixel at(const Atlas &atlas, int x, int y, int mip) {
    for (auto bounds : charts) {
        if (!bounds.contains(x, y, mip)) {
            continue;
        }
        int i = x - (bounds.x >> mip) + (bounds.offset >> mip);
        int j = y - (bounds.y >> mip);
        return atlas.texels[mipOffset(mip) + j * (width >> mip) + i];
    }
    return {};
}

inline double projectedScale(double cosine) {
    return .5 * std::sqrt(cosine + 1. / cosine);
}

inline Quad sample(const Atlas &atlas, double x, double y, double footprint, double scale = 1.) {
    if (x < 0 || x >= extent || y < 0 || y >= extent || footprint >= 48) {
        return {};
    }
    double m =
        std::clamp(std::log2(std::max(1., scale * footprint / pitch)), 0., double(levels - 1));
    Quad value{};
    for (int mip = int(m); mip <= std::min(int(m) + 1, levels - 1); mip++) {
        double u = x / (pitch << mip) - .5, v = y / (pitch << mip) - .5;
        int i = int(std::floor(u)), j = int(std::floor(v));
        double w = 1. - std::abs(m - mip);
        for (int dy = 0; dy < 2; dy++) {
            for (int dx = 0; dx < 2; dx++) {
                auto texel = at(atlas, i + dx, j + dy, mip);
                double contribution =
                    w * (1. - std::abs(u - i - dx)) * (1. - std::abs(v - j - dy)) / 255.;
                for (int c = 0; c < 4; c++) {
                    value[c] += texel[c] * contribution;
                }
            }
        }
    }
    double t = std::clamp((footprint - 16.) / 32., 0., 1.);
    for (int c = 0; c < 4; c++) {
        value[c] *= (c == 3 ? 1. : reflectanceRange) * (1. - t * t * (3. - 2. * t));
    }
    return value;
}
} // namespace farm::reference
