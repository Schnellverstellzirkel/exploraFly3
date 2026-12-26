#pragma once
#include "gpu.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace fly::wyvern {
// One 10.752 mm periodic leather sample. Trilinear filtering acts
// directly on surface slopes, reflectance variation and mean square
// slope. The last channel retains energy below the texel footprint.
struct SeatFinish {
    static constexpr float period = .010752f;
    static constexpr int width = 256;
    static constexpr int levels = 9;
    using Texel = std::array<uint8_t, 4>;
    std::vector<Texel> atlas;

    SeatFinish() : atlas((4 * width * width - 1) / 3) {
        struct Site {
            float x, y, weight, offset;
        };

        struct Footprint {
            float x = 0, y = 0, d = 3;
        };

        constexpr int nx = 14, ny = 19;
        constexpr float cellX = nx / period, cellY = ny / period;
        // A one-cell border makes the 3x3 neighbourhood periodic.
        std::array<std::array<Site, nx + 2>, ny + 2> sites;
        for (int j = 0; j < ny + 2; ++j) {
            for (int i = 0; i < nx + 2; ++i) {
                auto x = (i + nx - 1) % nx, y = (j + ny - 1) % ny;
                uint32_t h = x * 157 + y * 877 + 53;
                h = (h ^ (h >> 16)) * 0x7feb352du;
                h = (h ^ (h >> 15)) * 0x846ca68bu;
                h = h ^ (h >> 16);
                sites[j][i] = {i - .94f + (h & 255u) * (.88f / 255.f),
                               j - .94f + ((h >> 8) & 255u) * (.88f / 255.f),
                               .2f + ((h >> 16) & 255u) * (1.02f / 255.f),
                               .24f * ((h >> 24) / 127.5f - 1.f)};
            }
        }
        auto byte = [](float v) { return uint8_t(std::clamp(v + .5f, 0.f, 255.f)); };
        uint32_t rng = 187911399u;
        auto jitter = [&] {
            rng = rng * 747796405u + 2891336453u;
            return (int32_t(rng) >> 8) * (1.f / 8388608.f);
        };

        // One periodic displacement field. Use two bands with widely
        // separated periods to break straight furrows between the cells.
        struct Sample {
            float u, v;
        };

        std::array<Sample, 32 * 32> shape;
        for (auto &d : shape) {
            d = {jitter(), jitter()};
        }
        auto bend = [&](int i, int j, int block, int mask) {
            int x = i / block, y = j / block;
            float dx = float(i % block) / block, dy = float(j % block) / block;
            auto at = [&](int u, int v) { return shape[((v & mask) << 5) + (u & mask)]; };
            auto a = at(x, y), b = at(x + 1, y), c = at(x, y + 1), d = at(x + 1, y + 1);
            auto mix = [&](float p, float q, float r, float s) {
                float e = p + (q - p) * dx, f = r + (s - r) * dx;
                return e + (f - e) * dy;
            };
            return Sample{mix(a.u, b.u, c.u, d.u), mix(a.v, b.v, c.v, d.v)};
        };
        for (int j = 0; j < width; ++j) {
            float yy = (j + .5f) * (float(ny) / width);
            for (int i = 0; i < width; ++i) {
                auto low = bend(i, j, width / 8, 7);
                auto hi = bend(i, j, width / 32, 31);
                float y = yy + .23f * low.v + .105f * hi.v + .016f * jitter();
                float x = (i + .5f) * (float(nx) / width) + .23f * low.u + .105f * hi.u +
                          .016f * jitter();
                if (y < 0) {
                    y += ny;
                }
                if (x < 0) {
                    x += nx;
                }
                if (y >= ny) {
                    y -= ny;
                }
                if (x >= nx) {
                    x -= nx;
                }
                Footprint a, b;
                float weight = 1, poreX = 0;
                for (int s = 0; s < 3; ++s) {
                    auto row = &sites[int(y) + s][int(x)];
                    for (int t = 0; t < 3; ++t) {
                        float u = x - row[t].x, v = y - row[t].y;
                        float d = u * u + v * v;
                        if (d < a.d) {
                            b = a;
                            a = {u, v, d};
                            weight = row[t].weight;
                            poreX = row[t].offset;
                        } else if (d < b.d) {
                            b = {u, v, d};
                        }
                    }
                }
                // Difference of squared distances is linear across the
                // furrow. Differentiate the rounded profiles of this
                // furrow, its adjacent crown and the offset pore.
                float gap = b.d - a.d;
                float valley = std::exp2(-29.f * gap * gap);
                float pu = a.x + poreX, pv = a.y - .21f * (weight - .5f);
                float pore = std::exp2(-159.f * (pu * pu + pv * pv));
                float w = .00133f * gap * valley, g = .00181f * pore;
                float sx =
                    weight * (w * (b.x - a.x) + g * pu - .000045f * a.x) * cellX + .055f * jitter();
                float sy =
                    weight * (w * (b.y - a.y) + g * pv - .000045f * a.y) * cellY + .055f * jitter();
                float tint = 1.065f - weight * (.18f * valley + .35f * pore + .082f * a.d) +
                             .052f * jitter() + .043f * low.u;
                atlas[j * width + i] = {byte(sx * 255 + 128), byte(sy * 255 + 128),
                                        byte(tint * 127), byte(960 * (sx * sx + sy * sy))};
            }
        }
        // Repeated direct averages with ties rounded to even avoid
        // systematic half-step drift in the lowest mips.
        auto source = atlas.data();
        for (int dim = width; dim > 1; dim /= 2) {
            auto target = source + dim * dim;
            for (int y = 0; y < dim / 2; ++y) {
                for (int x = 0; x < dim / 2; ++x) {
                    auto block = source + (y * dim + x) * 2;
                    auto &p = target[y * (dim / 2) + x];
                    for (int i = 0; i < 4; i++) {
                        int k = block[0][i] + block[1][i] + block[dim][i] + block[dim + 1][i];
                        p[i] = (k + 1 + ((k >> 2) & 1)) >> 2;
                    }
                }
            }
            source = target;
        }
    }
};

inline void uploadSeatFinish(const Gpu &gpu, Image &image) {
    SeatFinish surface;
    image.upload(gpu, {surface.width, surface.width}, VK_FORMAT_R8G8B8A8_UNORM,
                 surface.atlas.data(), surface.atlas.size() * sizeof(SeatFinish::Texel),
                 surface.levels);
}
} // namespace fly::wyvern
