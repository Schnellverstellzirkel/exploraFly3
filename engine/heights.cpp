#include "resident_heights.hpp"
#include "resident_pages.hpp"
#include <algorithm>
#include <zstd.h>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#ifdef __SSE2__
#include <emmintrin.h>
#endif

namespace fly {
namespace {
// Invert Δx Δy by first prefixing vertically, then within each row.
// Arithmetic is modulo 2^16. The planar payload holds zigzag low bytes
// followed by high bytes, in scan order.
struct Prefix {
#ifdef __SSE2__
    __m128i row[gridSide / 8]{};
#else
    uint16_t row[gridSide]{};
#endif

    void restore(const uint8_t *low, const uint8_t *high, uint16_t *dst) {
#ifdef __SSE2__
        __m128i carry = _mm_setzero_si128();
        auto half = [&](int i, __m128i z) {
            __m128i d =
                _mm_xor_si128(_mm_srli_epi16(z, 1), _mm_srai_epi16(_mm_slli_epi16(z, 15), 15));
            auto p = row + i / 8;
            __m128i sum = _mm_add_epi16(*p, d);
            *p = sum;
            sum = _mm_add_epi16(sum, _mm_slli_si128(sum, 2));
            sum = _mm_add_epi16(sum, _mm_slli_si128(sum, 4));
            sum = _mm_add_epi16(sum, _mm_slli_si128(sum, 8));
            sum = _mm_add_epi16(sum, carry);
            _mm_storeu_si128(reinterpret_cast<__m128i *>(dst + i), sum);
            carry = _mm_shuffle_epi32(_mm_shufflehi_epi16(sum, 0xff), 0xff);
        };
        for (int x = 0; x < gridSide; x += 16) {
            auto lo = _mm_loadu_si128(reinterpret_cast<const __m128i *>(low + x));
            auto hi = _mm_loadu_si128(reinterpret_cast<const __m128i *>(high + x));
            half(x, _mm_unpacklo_epi8(lo, hi));
            half(x + 8, _mm_unpackhi_epi8(lo, hi));
        }
#else
        uint16_t prev = 0;
        for (int x = 0; x < gridSide; x++) {
            unsigned z = low[x] + (high[x] << 8);
            row[x] += uint16_t((z >> 1) ^ -(z & 1));
            prev += row[x];
            dst[x] = prev;
        }
#endif
    }
};

struct Decoder {
    static constexpr size_t block = 32 * gridSide;
    static_assert(gridArea % block == 0);
    std::unique_ptr<ZSTD_DCtx, decltype(&ZSTD_freeDCtx)> context{ZSTD_createDCtx(), ZSTD_freeDCtx};
    std::unique_ptr<uint8_t[]> io = std::make_unique_for_overwrite<uint8_t[]>(block * 2);

    Decoder() {
        // The entire uncompressed tile is 2^25 bytes. Bound the streaming
        // decoder's history even for a frame with no declared content size.
        static_assert(gridArea * 2 == 1 << 25);
        if (!context ||
            ZSTD_isError(ZSTD_DCtx_setParameter(context.get(), ZSTD_d_windowLogMax, 25))) {
            throw std::runtime_error("Terrain decoder initialization failed");
        }
    }

    void read(const char *path, uint16_t *dst, int width) {
        auto close = [](FILE *p) { std::fclose(p); };
        std::unique_ptr<FILE, decltype(close)> file(std::fopen(path, "rb"), close);
        if (!file || std::fseek(file.get(), 0, SEEK_END)) {
            throw std::runtime_error(std::string("Missing terrain file ") + path);
        }
        auto n = std::ftell(file.get());
        if (n < 12 || size_t(n) > ZSTD_compressBound(gridArea * 2) + 4) {
            throw std::runtime_error("Invalid terrain file size");
        }
        std::rewind(file.get());
        char magic[4];
        if (std::fread(magic, 1, 4, file.get()) != 4 || std::memcmp(magic, "EFH1", 4)) {
            throw std::runtime_error("Terrain header mismatch");
        }
        if (ZSTD_isError(ZSTD_DCtx_reset(context.get(), ZSTD_reset_session_only))) {
            throw std::runtime_error("Terrain decoder reset failed");
        }

        ZSTD_inBuffer in{io.get(), 0, 0};
        auto decoded = io.get() + block;
        ZSTD_outBuffer out{decoded, block, 0};
        Prefix prefix;
        size_t remain = size_t(n) - 4;
        int line = 0;
        size_t hint = 1;
        // A full output chunk may leave buffered data even after EOF.
        while (remain || in.pos < in.size || hint) {
            if (in.pos == in.size && remain) {
                size_t bytes = std::min(block, remain);
                if (std::fread(io.get(), 1, bytes, file.get()) != bytes) {
                    throw std::runtime_error("Short terrain read");
                }
                in = {io.get(), bytes, 0};
                remain -= bytes;
            }
            auto before = in.pos, produced = out.pos;
            hint = ZSTD_decompressStream(context.get(), &out, &in);
            if (ZSTD_isError(hint) || (before == in.pos && produced == out.pos)) {
                throw std::runtime_error("Corrupt terrain grid");
            }
            if (out.pos == block) {
                if (line >= 2 * gridSide) {
                    throw std::runtime_error("Excess terrain data");
                }
                // Park low bytes in the last half of each destination row.
                // Restoring [0,x) writes 2*x bytes, never reaching unread
                // bytes at gridSide+x. Each SIMD group reads before writing.
                for (size_t p = 0; p < block; p += gridSide, ++line) {
                    auto row = dst + (line % gridSide) * width;
                    auto lo = reinterpret_cast<uint8_t *>(row) + gridSide;
                    if (line < gridSide) {
                        std::memcpy(lo, decoded + p, gridSide);
                    } else {
                        prefix.restore(lo, decoded + p, row);
                    }
                }
                out.pos = 0;
            }
        }
        if (out.pos || line != 2 * gridSide) {
            throw std::runtime_error("Invalid terrain grid size");
        }
    }
};
} // namespace

void restore(const uint8_t *src, uint16_t *dst) {
    Prefix prefix;
    for (int y = 0; y < gridSide; ++y) {
        prefix.restore(src, src + gridArea, dst);
        src += gridSide;
        dst += gridSide;
    }
}

Heights resident::loadAtlas(std::span<const char *const> paths, int columns) {
    if (columns < 1 || paths.empty() || paths.size() % columns || columns > 4 ||
        paths.size() / columns > 4) {
        throw std::runtime_error("Invalid region layout");
    }
    auto values = resident::zeroGrid<uint16_t>(paths.size() * gridArea);
    if (std::all_of(paths.begin(), paths.end(), [](auto path) { return !path; })) {
        return values;
    }
    Decoder decoder;
    int width = gridSide * columns;
    for (int i = 0; i < int(paths.size()); ++i) {
        if (paths[i]) {
            int start = (i / columns) * gridSide * width + (i % columns) * gridSide;
            decoder.read(paths[i], values.data() + start, width);
        }
    }
    return values;
}

Heights loadHeights(const char *path) {
    if (!path) {
        throw std::invalid_argument("Null terrain path");
    }
    return resident::loadAtlas({&path, 1}, 1);
}
} // namespace fly
