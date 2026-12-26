// Bake a toroidal height and reflectance field. Independent of the terrain,
// cameras and seasons. Only this offline executable evaluates the joints.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <vector>
#include <zstd.h>

namespace {
constexpr int N = 1024;
constexpr int count = N * N;

struct Stone {
    float z;
    float albedo;
};

using Field = std::vector<Stone>;
using Pixel = std::array<float, 4>;

float sat(float x) {
    return std::clamp(x, 0.f, 1.f);
}

float ramp(float x) {
    x = sat(x);
    return x * x * (3.f - 2.f * x);
}

float square(float x) {
    return x * x;
}

uint32_t mixBits(uint32_t v) {
    v = (v ^ (v >> 16)) * 0x7feb352du;
    v = (v ^ (v >> 15)) * 0x846ca68bu;
    return v ^ (v >> 16);
}

float rnd(int i, int j, uint32_t seed) {
    uint32_t v = mixBits(uint32_t(i) * 0x9e3779b9u + uint32_t(j) * 0x85ebca77u + seed);
    return float(v >> 8) * (1.f / 8388608.f) - 1.f;
}

int wrap(int x, int n) {
    return (x % n + n) % n;
}

float noise(float u, float v, int nx, int ny, unsigned seed) {
    float x = u * nx, y = v * ny;
    int i = int(std::floor(x)), j = int(std::floor(y));
    x = ramp(x - i);
    y = ramp(y - j);
    int l = wrap(i, nx), r = wrap(i + 1, nx), a = wrap(j, ny), b = wrap(j + 1, ny);
    return std::lerp(std::lerp(rnd(l, a, seed), rnd(r, a, seed), x),
                     std::lerp(rnd(l, b, seed), rnd(r, b, seed), x), y);
}

// Rounded angular blocks with local tilts. The gap between the two
// nearest distances controls how far a point is from a joint.
struct Facet {
    float gap, tilt, value;
};

Facet joints(float u, float v, int nx, int ny, unsigned seed) {
    float x = u * nx, y = v * ny;
    int i = int(std::floor(x)), j = int(std::floor(y));
    float near = 100.f, next = 100.f;
    float tilt = 0, value = 0;
    for (int q = j - 1; q <= j + 1; q++) {
        for (int p = i - 1; p <= i + 1; p++) {
            int a = wrap(p, nx), b = wrap(q, ny);
            float dx = x - (float(p) + .5f + .446f * rnd(a, b, seed));
            float dy = y - (float(q) + .5f + .443f * rnd(a, b, seed + 1));
            float r = square(square(dx)) + square(square(dy));
            if (r < near) {
                next = near;
                near = r;
                tilt = dx * rnd(a, b, seed + 2) + dy * rnd(a, b, seed + 3);
                value = rnd(a, b, seed + 4);
            } else {
                next = std::min(next, r);
            }
        }
    }
    return {std::sqrt(std::sqrt(next)) - std::sqrt(std::sqrt(near)), tilt, value};
}

Stone at(float u, float v) {
    float coarse = noise(u, v, 6, 9, 106);
    float split = noise(u, v, 14, 26, 307);
    float fine = noise(u, v, 63, 97, 131);
    float grain = noise(u, v, 325, 317, 614);
    float x =
        u + .023f * noise(u, v, 5, 4, 124) + .0065f * noise(u, v, 13, 16, 259) + .0016f * fine;
    float y = v + .016f * coarse + .0041f * split + .0013f * fine + .00064f * grain;
    auto slab = joints(x + y, y, 12, 25, 1821);
    auto chip = joints(x - y, y, 51, 70, 2963);
    auto fleck = joints(x, y, 147, 180, 3026);
    float plane = ramp(.1f + slab.gap * 6.6f);
    float edge = ramp(.04f + chip.gap * 4.4f);
    float pit = ramp(.32f + fleck.gap * 3.1f);
    float fracture = ramp(.53f + .92f * noise(u, v, 7, 9, 24) + .36f * coarse + .22f * split);
    float mica = noise(x, y, 7, 92, 881);
    float bands = noise(x, y, 6, 32, 566);
    float film = noise(x, y, 36, 232, 534);
    float vein = ramp((.14f - std::abs(noise(x, y, 8, 66, 294))) * 10.f) *
                 ramp(.3f + .95f * bands + .42f * slab.value);
    float dark = ramp((.085f - std::abs(noise(x, y, 9, 47, 181))) * 14.f) * ramp(.5f + .8f * mica);
    float z = 10.f * coarse + 4.4f * split + 1.23f * fine + .25f * grain + 4.5f * bands +
              1.13f * mica + .32f * film + .48f * vein - .73f * dark;
    z += 6.2f * (slab.value + .38f * slab.tilt) * plane - 3.8f * (1.f - plane);
    z += (.28f + .94f * fracture) *
         (2.2f * (chip.value + .47f * chip.tilt) * edge - 1.42f * (1.f - edge) +
          .54f * (fleck.value * pit + .5f * fleck.tilt) - .54f * (1.f - pit));
    float value = .94f + .20f * coarse + .18f * split + .21f * slab.value + .21f * chip.value +
                  .18f * bands + .32f * mica + .20f * film + .17f * grain +
                  .39f * fleck.value * fracture;
    value = std::max(.28f, value) + .67f * vein;
    float ao =
        (.35f + .65f * plane) * (.59f + .41f * edge) * (.8f + .2f * pit) * (1.f - .52f * dark);
    return {z, std::min(3.2f, square(value) * ao)};
}

int index(int x, int y) {
    return (y & (N - 1)) * N + (x & (N - 1));
}

void bedrock(Field &f) {
    for (int y = 0; y < N; y++) {
        for (int x = 0; x < N; x++) {
            f[index(x, y)] = at((x + .5f) / N, (y + .5f) / N);
        }
    }
}

// Project a clipped, tilted block onto a draped surface. The four pairs of
// oblique support planes give angular facets, with rounded chipped edges.
void fragment(Field &field, int i, int octave, float radius) {
    auto key = [&](unsigned s) { return rnd(i, octave, s + 1583u); };
    float x0 = N * (.5f + .5f * key(0)), y0 = N * (.5f + .5f * key(1));
    float size = radius * (.88f + .24f * key(2));
    float aspect = .71f + .24f * key(3);
    float theta = 3.14159265f * key(4);
    float c = std::cos(theta) / size, s = std::sin(theta) / size;
    float dx = .37f * key(5), dy = .41f * key(6);
    float roof = .63f + .22f * key(7), tilt = .31f * key(8);
    float color = square(1.f + .37f * key(9));
    float depth = 1.08f * size * aspect;
    float cutA = .96f + .21f * key(10), cutB = .94f + .15f * key(11);
    int pad = int(std::ceil(1.5f * size));
    for (int y = int(y0) - pad; y <= int(y0) + pad; y++) {
        for (int x = int(x0) - pad; x <= int(x0) + pad; x++) {
            float a = x + .5f - x0, b = y + .5f - y0;
            float u = a * c - b * s, v = (a * s + b * c) / aspect;
            float d = std::min({1.f - std::abs(u), .92f - std::abs(v + tilt * u),
                                cutA - std::abs(u * .58f + v * .75f),
                                cutB - std::abs(u * .83f - v * .64f)});
            if (d <= 0.f) {
                continue;
            }
            float bevel = roof + dx * u + dy * v;
            float chip = std::min({3.4f * d, .86f - .53f * std::abs(v - u), bevel});
            float h = depth * chip;
            auto &site = field[index(x, y)];
            if (h > site.z) {
                site = {h, color * (.7f + .3f * ramp(d * 7.f))};
            }
        }
    }
}

void debris(Field &field) {
    std::fill(field.begin(), field.end(), Stone{0.f, .46f});
    // Inverse square cumulative block count. Descending radii preserve
    // the largest facets while pebbles fill cracks at the bottom.
    for (int octave = 0; octave < 5; ++octave) {
        float r = 20.f / float(1 << octave);
        int blocks = int(.292f * count / (r * r));
        for (int i = 0; i < blocks; ++i) {
            fragment(field, i, octave, r);
        }
    }
    for (int y = 0; y < N; y++) {
        for (int x = 0; x < N; x++) {
            auto &site = field[index(x, y)];
            float u = (x + .5f) / N, v = (y + .5f) / N;
            float low = noise(u, v, 17, 14, 301), high = noise(u, v, 139, 82, 462);
            float grain = rnd(x, y, 105);
            site.z += 2.9f * low + .72f * high + .31f * grain;
            site.albedo *= square(1.f + .26f * low + .15f * high + .28f * grain);
        }
    }
    // Cosine-weighted visible sky over the local horizon. Slopes for
    // direct illumination are stored separately and stay relightable.
    for (int y = 0; y < N; y++) {
        for (int x = 0; x < N; x++) {
            auto &site = field[index(x, y)];
            float sky = 0.f;
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    if (dx == 0 && dy == 0) {
                        continue;
                    }
                    float horizon = 0.f;
                    for (int s : {1, 2, 4, 8, 16, 32}) {
                        float delta = field[index(x + s * dx, y + s * dy)].z - site.z;
                        horizon = std::max(horizon, delta / s);
                    }
                    float d2 = float(dx * dx + dy * dy);
                    sky += d2 / (d2 + horizon * horizon);
                }
            }
            site.albedo *= .13f + .87f * sky / 8.f;
        }
    }
}

std::vector<uint8_t> bake(bool loose) {
    Field f(count);
    if (loose) {
        debris(f);
    } else {
        bedrock(f);
    }
    double mean = 0, base = 0;
    for (const auto &s : f) {
        mean += s.albedo;
        base += s.z;
    }
    mean /= count;
    base /= count;
    std::vector<Pixel> tex(count);
    for (int y = 0; y < N; y++) {
        for (int x = 0; x < N; x++) {
            auto p = f[index(x, y)];
            // Centred negative gradients approximate the normal components.
            float a = (f[index(x - 1, y)].z - f[index(x + 1, y)].z) * .5f;
            float b = (f[index(x, y - 1)].z - f[index(x, y + 1)].z) * .5f;
            float k = .5f / std::sqrt(1.46f + a * a + b * b);
            tex[index(x, y)] = {.5f + k * a, .5f + k * b, float(p.albedo / mean),
                                sat(.5f + float((p.z - base) * (loose ? .037 : .0205)))};
        }
    }
    std::vector<uint8_t> bytes;
    bytes.reserve((4 * count - 1) / 3 * 4);
    for (int size = N; size >= 1; size /= 2) {
        for (int p = 0; p < size * size; p++) {
            auto t = tex[p];
            t[2] = std::sqrt(t[2]) * (128.f / 255.f);
            for (float q : t) {
                bytes.push_back(uint8_t(std::lround(255 * sat(q))));
            }
        }
        // Filter radiance before encoding. Leave mipped slopes unnormalised.
        for (int j = 0; j < size / 2; j++) {
            for (int i = 0; i < size / 2; i++) {
                int p = 2 * (j * size + i);
                for (int c = 0; c < 4; c++) {
                    tex[j * (size / 2) + i][c] = .25f * (tex[p][c] + tex[p + 1][c] +
                                                         tex[p + size][c] + tex[p + size + 1][c]);
                }
            }
        }
    }
    return bytes;
}

void save(const std::vector<uint8_t> &bytes, const char *path) {
    auto ctx = ZSTD_createCCtx();
    if (!ctx) {
        throw std::runtime_error("Zstandard setup failed");
    }
    ZSTD_CCtx_setParameter(ctx, ZSTD_c_checksumFlag, 1);
    ZSTD_CCtx_setParameter(ctx, ZSTD_c_compressionLevel, 6);
    std::vector<uint8_t> dst(ZSTD_compressBound(bytes.size()));
    auto size = ZSTD_compress2(ctx, dst.data(), dst.size(), bytes.data(), bytes.size());
    ZSTD_freeCCtx(ctx);
    if (ZSTD_isError(size)) {
        throw std::runtime_error("Compression failed");
    }
    FILE *f = fopen(path, "wb");
    if (!f) {
        throw std::runtime_error("Cannot open material output");
    }
    bool ok = fwrite(dst.data(), 1, size, f) == size;
    if (fclose(f) != 0 || !ok) {
        throw std::runtime_error("Short material write");
    }
    auto p = bytes.data() + bytes.size() - 4;
    printf("%zu bytes · terminal mip %u %u %u %u\n", size, p[0], p[1], p[2], p[3]);
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 2 && argc != 3) {
        throw std::runtime_error("Expected bedrock.mat.zst [debris.mat.zst]");
    }
    save(bake(false), argv[1]);
    if (argc > 2) {
        save(bake(true), argv[2]);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
