#pragma once
// Offline vegetation, summer snow fraction and relative ground response.
// Contains modified Copernicus Sentinel data 2018. Terrain and canopy
// adapted from © Kartverket CC BY 4.0. See assets/SOURCES.md.
#include "crown-fit.hpp"
#include "../research/geology/snow.hpp"
#include "heights.hpp"
#include <cstdio>
#include <zstd.h>

namespace source {

inline float aerialCover(const Canopy &lidar, int x, int y, float fallback, float green) {
    x -= lidarX;
    y -= lidarY;
    int margin = std::min({x, y, N - x - 10, N - y - 10});
    if (margin < 0) {
        return fallback;
    }
    float covered = 0;
    for (int row = 0; row < 10; ++row) {
        for (int col = 0; col < 10; ++col) {
            float h = lidar.cover[(y + row) * N + x + col];
            covered += smooth(2, 5, h);
        }
    }
    // Taper the confidence in the airborne returns near the edge of the survey.
    return std::lerp(fallback, covered * .01f * smooth(.1f, .55f, green), smooth(0, 100, margin));
}

inline void writeCover(const char *out, const std::vector<uint16_t> &data) {
    size_t bytes = data.size() * 2;
    std::vector<uint8_t> compressed(ZSTD_compressBound(bytes));
    auto ctx = ZSTD_createCCtx();
    if (!ctx) {
        throw std::runtime_error("Can't allocate compressor");
    }
    ZSTD_CCtx_setParameter(ctx, ZSTD_c_checksumFlag, 1);
    ZSTD_CCtx_setParameter(ctx, ZSTD_c_compressionLevel, 6);
    auto n = ZSTD_compress2(ctx, compressed.data(), compressed.size(), data.data(), bytes);
    ZSTD_freeCCtx(ctx);
    if (ZSTD_isError(n)) {
        throw std::runtime_error("Unable to compress");
    }
    auto f = fopen(out, "wb");
    if (!f || fwrite(compressed.data(), 1, n, f) != n || fclose(f)) {
        throw std::runtime_error("Can't write vegetation");
    }
    printf("%s · %zu bytes\n", out, n);
}

inline void generate(const char *fieldFile, const char *out, const Spectra &spec,
                     const Spectra &june, const Canopy &lidar, const Regression &model) {
    if (spec.west != june.west || spec.south != june.south || spec.red.empty() ||
        spec.nir.empty()) {
        throw std::runtime_error("Mismatched seasonal surveys");
    }
    const auto surface = fly::loadHeights(fieldFile);
    std::vector<uint16_t> result(N * N);
    int missing = 0, samples = 0;
    double crowns = 0, snow = 0;
    for (int y = 1; y < N - 1; ++y) {
        for (int x = 1; x < N - 1; ++x) {
            int i = x + y * N;
            auto at = [&](int row, int col) -> float {
                return float(fly::altitude(surface[i + row * N + col]));
            };
            // Survey samples are centred between four terrain nodes.
            float a = at(0, 0), b = at(0, 1), c = at(1, 0), d = at(1, 1);
            if (std::max({a, b, c, d}) < 0) {
                continue;
            }
            float h = (a + b + c + d) * .25f, dx = (b + d - a - c) * .05f,
                  dy = (c + d - a - b) * .05f;
            float nz = 1 / std::sqrt(1 + dx * dx + dy * dy);
            int green = spec.green[i], red = spec.red[i], nir = spec.nir[i], swir = spec.swir[i];
            ++samples;
            float vegetation = clamp(index2(nir, red));
            float illumination = std::max(0.f, (.736f - .114f * dx + .667f * dy) * nz);
            float lit = (.736f * nz + .4f) / (illumination + .4f);
            float fsc = .5f + .5f * std::tanh(2.65f * index2(green, swir) - 1.42f);
            // Reject glacial lakes with positive NDSI but low red and near-IR.
            fsc *= smooth(650, 1450, red * lit) * smooth(350, 1200, nir * lit);
            fsc = earlySnow(june, spec, i, dx, dy, nz, lit, fsc);
            float brightness = clamp(.5f * std::sqrt(lit * (green * .74f + red * .26f) * (.001f)));
            float predicted =
                h < 1150 && vegetation > .08f ? model.cover(observe(spec, i, h, dx, dy)) : 0.f;
            float canopy =
                aerialCover(lidar, spec.west + 10 * x, spec.south + 10 * y, predicted, vegetation);
            canopy *= smooth(1100, 850, h) * smooth(.12f, .4f, vegetation) * smooth(-.2f, 2, h);
            if (!green && !red && !nir && !swir) {
                ++missing;
                vegetation = smooth(1300, 400, h) * smooth(.3f, .95f, nz) * .7f;
                fsc = .5f;
                canopy = vegetation * smooth(820, 500, h);
                brightness = .5f;
            }
            auto q = [](float f) { return int(clamp(f) * 15 + .5f); };
            // Vulkan B4G4R4A4_UNORM_PACK16 from high nibble to low.
            result[i] =
                uint16_t(q(canopy) << 12 | q(fsc) << 8 | q(vegetation) << 4 | q(brightness));
            crowns += canopy;
            snow += fsc;
        }
    }
    printf("%d land pixels · missing %d · 10m area-weighted canopy %.2f km² · snow %.2f km²\n",
           samples, missing, crowns * .0001, snow * .0001);
    writeCover(out, result);
}
} // namespace source
