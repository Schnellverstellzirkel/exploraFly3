#pragma once
#include "branches.hpp"
#include "space.hpp"
#include <array>
#include <map>

namespace fly::branches::test {
// A collimated beam intercepts a projected opaque silhouette exactly once.
// Compare this area from the GPU with the sum of each triangle's projected
// area times its mask and predicted visibility. Ignore neighbour shading.
class BeamTest {
    const Library &lib;
    std::map<std::array<uint32_t, 3>, V3> table;

    static double snorm(uint32_t x, int w) {
        int m = 1 << (w - 1);
        return (int(x & (2 * m - 1)) - ((x & m) ? 2 * m : 0)) / double(m - 1);
    }

    static V3 position(Vertex a, double r, double h) {
        return {r * 1.5 * snorm(a.xy, 16), r * 1.5 * snorm(a.xy >> 16, 16),
                h * 1.125 * snorm(a.heightLight, 16)};
    }

    static double beam(Vertex a, V3 sun) {
        auto v = a.normalTint;
        V3 n{snorm(v, 8), snorm(v >> 8, 8), snorm(v >> 16, 8)};
        double sky = ((a.heightLight >> 16) & 255u) / 255.;
        double code = (a.heightLight >> 24) / 255.;
        bool wood = v >> 31;
        double slope = wood ? (code - .5) * (8. / 3.) : code * 1.5;
        sun.z = sun.z * sun.z * sun.z - .25;
        return std::clamp(sky + slope * (wood ? sun.z : dot(n, sun)), 0., 1.);
    }

    static V3 uv(uint32_t pair) {
        constexpr double scale = double(Library::width) / 65535.;
        return {double(pair & 65535u) * scale - .5, double(pair >> 16) * scale - .5};
    }

    // Integrate the barycentric weights over covered texel centres once
    // per triangle layout. The mask and UVs come from the public atlas.
    V3 weights(uint32_t p, uint32_t q, uint32_t r) {
        auto [it, inserted] = table.try_emplace({p, q, r});
        if (!inserted) {
            return it->second;
        }
        V3 a = uv(p), b = uv(q), c = uv(r);
        int x0 = int(std::ceil(std::min({a.x, b.x, c.x}))), x1 = int(std::max({a.x, b.x, c.x}));
        int y0 = int(std::ceil(std::min({a.y, b.y, c.y}))), y1 = int(std::max({a.y, b.y, c.y}));
        double inv = 1. / cross(b - a, c - a).z;
        int n = 0;
        V3 sum{};
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                V3 delta{double(x) - a.x, double(y) - a.y};
                double u = cross(delta, c - a).z * inv;
                double v = cross(b - a, delta).z * inv;
                if (u < 0. || v < 0. || u + v > 1.) {
                    continue;
                }
                ++n;
                if (lib.atlas[4 * (y * Library::width + x) + 3] >= 128) {
                    sum += V3{1. - u - v, u, v};
                }
            }
        }
        it->second = sum / double(n);
        return it->second;
    }

  public:
    explicit BeamTest(const Library &data) : lib(data) {}

    V3 area(Draw draw, V3 sun, double r, double h, double stretch = 1.) {
        V3 ray = unit({sun.x, sun.y, sun.z * stretch});
        double unoccluded = 0., predicted = 0., foliage = 0.;
        auto *mesh = lib.vertices.data() + draw.firstVertex;
        auto *index = lib.indices.data() + draw.firstIndex;
        for (uint32_t i = 0; i < draw.indexCount; i += 3) {
            Vertex a = mesh[index[i]], b = mesh[index[i + 1]], c = mesh[index[i + 2]];
            V3 base = position(a, r, h);
            double size = .5 * dot(cross(position(b, r, h) - base, position(c, r, h) - base), sun);
            bool wood = a.normalTint >> 31;
            if (wood && size <= 0.) {
                continue;
            }
            V3 w = wood ? V3{1., 1., 1.} / 3. : weights(a.uv, b.uv, c.uv);
            double projected = std::abs(size) * (w.x + w.y + w.z);
            unoccluded += projected;
            if (!wood) {
                foliage += projected;
            }
            predicted += std::abs(size) * dot(w, {beam(a, ray), beam(b, ray), beam(c, ray)});
        }
        return {predicted, unoccluded, foliage};
    }
};
} // namespace fly::branches::test
