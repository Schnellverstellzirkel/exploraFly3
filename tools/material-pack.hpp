#pragma once
#include <cstdio>
#include <jpeglib.h>
#include <zstd.h>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <stdexcept>
#include <vector>
#include <array>

namespace material {
constexpr int N = 1024;
using Plane = std::vector<uint8_t>;
using Pixel = std::array<double, 4>;

inline Plane readPlane(const char *path) {
    auto file = fopen(path, "rb");
    if (!file) {
        throw std::runtime_error("Missing surface scan");
    }
    jpeg_decompress_struct d{};
    jpeg_error_mgr errors;
    d.err = jpeg_std_error(&errors);
    jpeg_create_decompress(&d);
    jpeg_stdio_src(&d, file);
    jpeg_read_header(&d, true);
    d.out_color_space = JCS_RGB;
    jpeg_start_decompress(&d);
    if (d.output_width != N || d.output_height != N || d.output_components != 3) {
        throw std::runtime_error("Expected 1K RGB source");
    }
    Plane bytes(3 * N * N);
    for (int y = N - 1; y >= 0; y--) {
        auto row = bytes.data() + y * N * 3;
        if (!jpeg_read_scanlines(&d, &row, 1)) {
            throw std::runtime_error("Truncated surface scan");
        }
    }
    jpeg_finish_decompress(&d);
    jpeg_destroy_decompress(&d);
    fclose(file);
    return bytes;
}

// The second component of the residual moments can be filtered in
// exactly the same order as the other three linear statistics.
inline int writeMaterial(std::vector<Pixel> &data, double average, const char *path) {
    // Channel B encodes square root of relative linear reflectance.
    Plane payload;
    for (int n = N; n >= 1; n /= 2) {
        for (int i = 0; i < n * n; i++) {
            for (int j = 0; j < 4; j++) {
                double v = data[i][j];
                if (j == 2) {
                    v = 128. * std::sqrt(v / average);
                }
                payload.push_back(uint8_t(std::clamp(std::lround(v), 0l, 255l)));
            }
        }
        // Filter linear reflectance. Do not normalize averaged normal slopes.
        for (int y = 0; y < n / 2; y++) {
            for (int x = 0; x < n / 2; x++) {
                int i = 2 * (y * n + x);
                for (int c = 0; c < 4; c++) {
                    data[y * n / 2 + x][c] =
                        .25 * (data[i][c] + data[i + 1][c] + data[i + n][c] + data[i + n + 1][c]);
                }
            }
        }
    }
    auto ctx = ZSTD_createCCtx();
    if (!ctx) {
        throw std::runtime_error("Compression failed");
    }
    ZSTD_CCtx_setParameter(ctx, ZSTD_c_checksumFlag, 1);
    ZSTD_CCtx_setParameter(ctx, ZSTD_c_compressionLevel, 6);
    Plane out(ZSTD_compressBound(payload.size()));
    auto size = ZSTD_compress2(ctx, out.data(), out.size(), payload.data(), payload.size());
    ZSTD_freeCCtx(ctx);
    if (ZSTD_isError(size)) {
        throw std::runtime_error("Compression failed");
    }
    FILE *file = fopen(path, "wb");
    if (!file || fwrite(out.data(), 1, size, file) != size || fclose(file)) {
        throw std::runtime_error("Cannot write surface data");
    }
    auto last = payload.data() + payload.size() - 4;
    printf("%zu bytes · mean reflectance %.4f · final mip %u %u %u %u\n", size, average, last[0],
           last[1], last[2], last[3]);
    if (last[2] != 128) {
        return 1;
    }
    return 0;
}
} // namespace material
