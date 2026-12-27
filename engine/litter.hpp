#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

// Sub-centimetre forest floor relief. A toroidal 1.024 m patch at
// two millimetres per sample. All arithmetical averages in the mip
// chain are moments, so a resolved vein can disappear into a distant
// clump without changing the mean energy or introducing black fringes.
namespace fly::duff {
inline constexpr int side = 512, levels = 10;

struct Surface {
    float z{}, tint{}, wood{};
};

struct Texel {
    uint8_t x, y, b, a;
};

static_assert(sizeof(Texel) == 4);

inline std::vector<Texel> material() {
    std::vector<Surface> bone(side * side);
    auto at = [&](int x, int y) -> Surface & {
        return bone[(x & (side - 1)) + (y & (side - 1)) * side];
    };
    uint32_t seq = 0x6ab94d1bu;
    auto random = [&]() {
        seq ^= seq << 13;
        seq ^= seq >> 17;
        seq ^= seq << 5;
        return float(seq >> 8) * (1.f / 16777216);
    };
    for (auto &p : bone) {
        p = {.74f * random(), .28f + .42f * random(), 0.f};
    }
    // Successive layers of humus granules, fragments of woody axes,
    // curled leaf blades and loose needles. Height is in sample units.
    for (int k = 0; k < 51000; ++k) {
        bool crumb = k < 40500, twig = k >= 40500 && k < 40560, leaf = k >= 40560 && k < 40950;
        int cx = int(random() * side), cy = int(random() * side);
        float a = random() * 6.28318531f, dx = std::cos(a), dy = std::sin(a);
        float b = random(), c = random();
        float length = crumb  ? 1.3f + 2.9f * b
                       : twig ? 12.f + 40.f * b
                       : leaf ? 4.f + 8.f * b
                              : 1.75f + 9.f * b * b;
        float width = crumb  ? length * (.45f + .35f * c)
                      : twig ? 1.25f + 1.6f * c
                      : leaf ? length * (.27f + .32f * c)
                             : .39f + .24f * c;
        float curl = leaf ? 1.6f * (random() - .5f) : crumb ? 0.f : .58f * (random() - .5f);
        float hue = random(), light = .17f + .5f * hue + .28f * random();
        float depth = at(cx, cy).z;
        int rx = int(std::abs(dx) * length + std::abs(dy) * (width + std::abs(curl))) + 1;
        int ry = int(std::abs(dy) * length + std::abs(dx) * (width + std::abs(curl))) + 1;
        for (int y = -ry; y <= ry; ++y) {
            for (int x = -rx; x <= rx; ++x) {
                float u = (x * dx + y * dy) / length;
                if (std::abs(u) >= 1.f) {
                    continue;
                }
                float v = (y * dx - x * dy - curl * u * u) / width;
                float shape = 1.f - v * v - (crumb || leaf ? u * u : .35f * u * u);
                if (shape <= 0) {
                    continue;
                }
                auto &p = at(cx + x, cy + y);
                float rise = crumb  ? width * shape
                             : twig ? .9f * width * shape
                             : leaf ? .54f * std::abs(v) + .37f * u * u
                                    : .42f * shape;
                float h = crumb ? rise : .32f + depth + rise;
                if (h <= p.z) {
                    continue;
                }
                float grain = leaf && std::abs(v) < .07f ? .18f : .055f * random();
                p = {h, light + grain, crumb ? 0.f : twig ? .9f : leaf ? hue : .18f + .53f * hue};
            }
        }
    }
    auto byte = [](float v) { return uint8_t(std::clamp(v + .5f, 0.f, 255.f)); };
    std::vector<Texel> data((side * side * 4 - 1) / 3);
    for (int j = 0; j < side; ++j) {
        for (int i = 0; i < side; ++i) {
            Surface v = at(i, j);
            float e = at(i + 1, j).z, w = at(i - 1, j).z, n = at(i, j + 1).z, s = at(i, j - 1).z;
            float shelter = std::max(0.f, e + w + n + s - 4.f * v.z);
            float weight = v.tint / (1.f + .29f * shelter);
            data[j * side + i] = {byte(128.f + 63.f * weight * (w - e)),
                                  byte(128.f + 63.f * weight * (s - n)), byte(255.f * weight),
                                  byte(255.f * v.wood)};
        }
    }
    size_t read = 0, write = side * side;
    for (int n = side; n > 1; n >>= 1) {
        size_t next = write;
        for (int j = 0; j < n; j += 2) {
            for (int i = 0; i < n; i += 2) {
                const auto *v = &data[read + j * n + i];
                auto mean = [&](uint8_t Texel::*m) {
                    unsigned sum = v[0].*m + v[1].*m + v[n].*m + v[n + 1].*m;
                    return uint8_t((sum + 1 + ((sum >> 2) & 1u)) >> 2);
                };
                data[write++] = {mean(&Texel::x), mean(&Texel::y), mean(&Texel::b),
                                 mean(&Texel::a)};
            }
        }
        read = next;
    }
    return data;
}
} // namespace fly::duff
