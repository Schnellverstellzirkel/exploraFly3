#pragma once
#include "gpu.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace fly {

// One stroke has no preferred end. Accumulate area and two components of
// the axial second moment, plus area of scattering particles. All four
// measures are additive at intersections and across mip footprints.
struct GlassWear {
    static constexpr int width = 2048, height = 1024, levels = 12;
    static constexpr float spacing = .0006f; // metres
    using Ink = std::array<uint8_t, 4>;
    std::vector<Ink> atlas;

    explicit GlassWear(uint32_t seed) {
        struct Deposit {
            float stroke, xxMinusYY, xy2, dust;
        };

        std::vector<Deposit> sheet(width * height);
        auto random = [&] {
            seed = 1664525u * seed + 1013904223u;
            return float(seed >> 8) * (1.f / 16777216.f);
        };
        // Bilinear tent splat, including the neighbours on the other side
        // of a boundary. A particle retains its area at any subtexel phase.
        auto splat = [&](float x, float y, Deposit d) {
            int i = int(std::floor(x)), j = int(std::floor(y));
            float fx = x - i, fy = y - j;
            auto add = [&](int u, int v, float a) {
                auto &e = sheet[(v & (height - 1)) * width + (u & (width - 1))];
                e.stroke += d.stroke * a;
                e.xxMinusYY += d.xxMinusYY * a;
                e.xy2 += d.xy2 * a;
                e.dust += d.dust * a;
            };
            add(i, j, (1.f - fx) * (1.f - fy));
            add(i + 1, j, fx * (1.f - fy));
            add(i, j + 1, (1.f - fx) * fy);
            add(i + 1, j + 1, fx * fy);
        };
        auto groove = [&](float x, float y, float theta, float bend, float length, float gauge) {
            int steps = int(std::ceil(1.7f * length / spacing));
            float ds = length / (spacing * steps), da = bend / steps;
            float dx = std::cos(theta), dy = std::sin(theta);
            float c = std::cos(da), s = std::sin(da);
            for (int j = 0; j < steps; ++j) {
                float t = (j + .5f) / steps;
                float a = ds * (gauge / spacing) * (4.f * t * (1.f - t));
                splat(x, y, {a, a * (dx * dx - dy * dy), 2.f * a * dx * dy, 0.f});
                x += ds * dx;
                y += ds * dy;
                float next = c * dx - s * dy;
                dy = s * dx + c * dy;
                dx = next;
            }
        };
        // Arc families left by a cloth, short fore-aft scores in the flow
        // direction and sparse isolated nicks. Lengths and widths are in m.
        for (int i = 0; i < 1350; ++i) {
            float x = random() * width, y = random() * height;
            float theta = random() * 6.283185f, bend = (random() - .5f) * 1.6f;
            float length = .005f + .076f * random() * random();
            int strokes = 1 + int(4.f * random() * random());
            for (int k = 0; k < strokes; ++k) {
                float px = x + 17.f * random(), py = y + 17.f * random();
                float angle = theta + .1f * random(), reach = length * (.5f + random());
                groove(px, py, angle, bend, reach, .000006f + .000041f * random() * random());
            }
        }
        for (int i = 0; i < 2200; ++i) {
            float x = random() * width, y = random() * height;
            float angle = 1.25f + .64f * random(), curve = .28f * (random() - .5f);
            float length = .003f + .036f * random() * random();
            groove(x, y, angle, curve, length, .000009f + .000021f * random());
        }
        for (int i = 0; i < 7200; ++i) {
            float x = random() * width, y = random() * height;
            float radius = (.000025f + .000244f * random() * random() * random()) / spacing;
            splat(x, y, {0, 0, 0, 3.141593f * radius * radius});
        }

        // Encode from unquantized moments at every level. Dividing a
        // quantized parent repeatedly loses sparse, sub-pixel coverage.
        atlas.reserve(4 * width * height / 3 + 1);
        auto encode = [](float x) { return uint8_t(std::clamp(x + .5f, 0.f, 255.f)); };
        float gain = 1.f;
        for (int w = width, h = height;;) {
            for (int i = 0; i < w * h; ++i) {
                const auto &p = sheet[i];
                atlas.push_back(
                    {encode(2040.f * gain * p.stroke), encode(128.f + 1016.f * gain * p.xxMinusYY),
                     encode(128.f + 1016.f * gain * p.xy2), encode(768.f * gain * p.dust)});
            }
            if (w == 1) {
                break;
            }
            // Last rectangular level is 2x1.
            int stride = h > 1 ? w : 0;
            for (int y = 0; y < std::max(1, h / 2); ++y) {
                for (int x = 0; x < w / 2; ++x) {
                    const auto *p = &sheet[y * 2 * w + x * 2];
                    auto mean = [&](float Deposit::*channel) {
                        return .25f * (p[0].*channel + p[1].*channel + p[stride].*channel +
                                       p[stride + 1].*channel);
                    };
                    sheet[y * (w / 2) + x] = {mean(&Deposit::stroke), mean(&Deposit::xxMinusYY),
                                              mean(&Deposit::xy2), mean(&Deposit::dust)};
                }
            }
            // Double the encoding gain when linear density halves.
            // abrasion() compensates before trilinear interpolation.
            gain = std::min(32.f, 2.f * gain);
            w /= 2;
            h = std::max(1, h / 2);
        }
    }

    void upload(const Gpu &gpu, Image &image) const {
        image.upload(gpu, {width, height}, VK_FORMAT_R8G8B8A8_UNORM, atlas.data(),
                     atlas.size() * sizeof(Ink), levels);
    }
};
} // namespace fly
