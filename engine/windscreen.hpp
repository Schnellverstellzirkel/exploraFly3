#pragma once
#include "gpu.hpp"
#include "space.hpp"
#include <array>
#include <stdexcept>

namespace fly::windscreen {
using vec4 = F4;
#include "../shaders/wind_table.inc"

struct Bend {
    V3 axis;
    double mass;
};

namespace traveler {
#include "../shaders/traveler_wind.inc"

// The surface is G(p)=1. Positive homogeneity makes grad G the normal
// of the supporting plane grad G . p = 1. The input ray has d.y = 1.
inline V3 support(V3 d) {
    V3 n = plane;
    for (auto &bend : profile) {
        double t = dot(d, bend.axis);
        double w = bend.mass / std::sqrt(t * t + radius * radius);
        n += bend.axis * (w * t);
        n.y += radius * radius * w;
    }
    return n;
}
} // namespace traveler

inline void prepare(const Gpu &gpu, Image &surface, V3 (*support)(V3)) {
    using Element = std::array<int16_t, 4>;
    std::array<Element, paneRows * paneColumns> table;
    auto encode = [](double x, double bias, double scale) {
        double v = (x - bias) / scale;
        if (!(std::abs(v) <= 1.)) {
            throw std::runtime_error("Optical surface outside plane quantization range");
        }
        return int16_t(std::lround(32767. * v));
    };
    for (int y = 0; y < paneRows; y++) {
        double z =
            std::lerp(double(paneBounds.y), double(paneBounds.w), double(y) / (paneRows - 1));
        for (int x = 0; x < paneColumns; x++) {
            double u = std::lerp(double(paneBounds.x), double(paneBounds.z),
                                 double(x) / (paneColumns - 1));
            V3 d{u, 1., z};
            V3 n = support(d);
            double f = dot(n, d);
            if (!(f > 0.)) {
                throw std::runtime_error("Optical surface is behind the nominal eye");
            }
            table[y * paneColumns + x] = {
                encode(n.x, paneBias.x, paneRange.x), encode(n.y, paneBias.y, paneRange.y),
                encode(n.z, paneBias.z, paneRange.z), encode(f, paneBias.w, paneRange.w)};
        }
    }
    surface.upload(gpu, {paneColumns, paneRows}, VK_FORMAT_R16G16B16A16_SNORM, table.data(),
                   sizeof(table), 1);
}
} // namespace fly::windscreen
