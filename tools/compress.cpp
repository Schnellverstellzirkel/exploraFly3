#include "heights.hpp"
#include <zstd.h>
#include <cstdio>
#include <algorithm>
#include <chrono>
#include <stdexcept>
using namespace fly;
using Clock = std::chrono::steady_clock;

double elapsed(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

int main(int argc, char **argv) try {
    if (argc != 3) {
        return 2;
    }
    Heights a(gridArea);
    auto file = fopen(argv[1], "rb");
    if (!file || fread(a.data(), 2, gridArea, file) != gridArea || fgetc(file) != EOF) {
        throw std::runtime_error("Incorrect raw data");
    }
    fclose(file);
    std::vector<uint8_t> bits(gridArea * 2), encoded(ZSTD_compressBound(bits.size())),
        decoded(bits.size());
    auto ctx = ZSTD_createCCtx();
    if (!ctx || ZSTD_isError(ZSTD_CCtx_setParameter(ctx, ZSTD_c_checksumFlag, 1)) ||
        ZSTD_isError(ZSTD_CCtx_setParameter(ctx, ZSTD_c_compressionLevel, 6))) {
        throw std::runtime_error("Zstd setup failed");
    }
    for (int mode = 0; mode < 3; mode++) {
        for (int i = 0; i < gridArea; i++) {
            int h = a[i];
            if (mode) {
                if (i % gridSide) {
                    h -= a[i - 1];
                }
                if (mode == 2 && i >= gridSide) {
                    h -= a[i - gridSide];
                    if (i % gridSide) {
                        h += a[i - gridSide - 1];
                    }
                }
                int16_t signedDelta = int16_t(h);
                h = uint16_t(2 * signedDelta ^ (signedDelta >> 15));
            }
            bits[i] = uint8_t(h);
            bits[i + gridArea] = uint8_t(h >> 8);
        }
        size_t bytes =
            ZSTD_compress2(ctx, encoded.data(), encoded.size(), bits.data(), bits.size());
        if (ZSTD_isError(bytes)) {
            throw std::runtime_error("Compression failed");
        }
        auto t = Clock::now();
        for (int k = 0; k < 4; k++) {
            if (ZSTD_decompress(decoded.data(), decoded.size(), encoded.data(), bytes) !=
                bits.size()) {
                throw std::runtime_error("Bad decompression");
            }
        }
        double ms = elapsed(t) / 4;
        if (decoded != bits) {
            throw std::runtime_error("Damaged residuals");
        }
        printf("predictor %d · %zu bytes · %.3f ms raw zstd decode\n", mode, bytes, ms);
        if (mode != 2) {
            continue;
        }
        t = Clock::now();
        Heights check(gridArea);
        for (int k = 0; k < 10; k++) {
            restore(decoded.data(), check.data());
        }
        printf("reconstruction %.3f ms\n", elapsed(t) / 10);
        if (check != a) {
            throw std::runtime_error("Reconstruction failed");
        }
        auto out = fopen(argv[2], "wb");
        if (!out || fwrite("EFH1", 4, 1, out) != 1 ||
            fwrite(encoded.data(), 1, bytes, out) != bytes || fclose(out)) {
            throw std::runtime_error("Terrain output failed");
        }
        t = Clock::now();
        auto reloaded = loadHeights(argv[2]);
        printf("full load %.2f ms · %zu heights\n", elapsed(t), reloaded.size());
        if (reloaded != a) {
            throw std::runtime_error("Round trip failed");
        }
    }
    ZSTD_freeCCtx(ctx);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 1;
}
