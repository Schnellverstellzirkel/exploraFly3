#include "stamp.hpp"
#include "terrain.hpp"
#include <zstd.h>
#include <sys/mman.h>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#ifdef __SSE2__
#include <emmintrin.h>
#endif

using namespace fly;
using resident_lab::Mark;

namespace {
constexpr size_t raw = 2ull * gridArea;

void huge(void *ptr, size_t bytes) {
    // Limit this optional experiment to full, aligned 2 MiB subranges.
    constexpr uintptr_t mask = (1u << 21) - 1;
    auto first = reinterpret_cast<uintptr_t>(ptr);
    auto begin = (first + mask) & ~mask, end = (first + bytes) & ~mask;
    if (ptr && end > begin &&
        madvise(reinterpret_cast<void *>(begin), end - begin, MADV_HUGEPAGE)) {
        throw std::runtime_error("THP hint rejected");
    }
}

struct Rows {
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
        for (int x = 0; x < gridSide; ++x) {
            unsigned z = low[x] + (high[x] << 8);
            row[x] += uint16_t((z >> 1) ^ -(z & 1));
            prev += row[x];
            dst[x] = prev;
        }
#endif
    }
};

struct Source {
    struct Close {
        void operator()(FILE *p) const { std::fclose(p); }
    };

    std::unique_ptr<FILE, Close> f;
    size_t size{};

    Source(const char *path) : f(std::fopen(path, "rb")) {
        if (!f || std::fseek(f.get(), 0, SEEK_END)) {
            throw std::runtime_error("Missing tile");
        }
        auto n = std::ftell(f.get());
        if (n < 12 || size_t(n) > ZSTD_compressBound(raw) + 4) {
            throw std::runtime_error("Invalid tile length");
        }
        size = size_t(n) - 4;
        std::rewind(f.get());
        char magic[4];
        if (std::fread(magic, 1, 4, f.get()) != 4 || std::memcmp(magic, "EFH1", 4)) {
            throw std::runtime_error("Bad EFH1");
        }
    }

    void read(void *dst, size_t bytes) {
        if (std::fread(dst, 1, bytes, f.get()) != bytes) {
            throw std::runtime_error("Short tile");
        }
    }
};

using Context = std::unique_ptr<ZSTD_DCtx, decltype(&ZSTD_freeDCtx)>;

struct Decoder {
    Context ctx{ZSTD_createDCtx(), ZSTD_freeDCtx};
    std::unique_ptr<uint8_t[]> input, output;
    size_t capacity{};
    static constexpr size_t block = 32 * gridSide;

    explicit Decoder(bool streaming, bool hint) {
        if (!ctx) {
            throw std::bad_alloc();
        }
        if (ZSTD_isError(ZSTD_DCtx_setParameter(ctx.get(), ZSTD_d_windowLogMax, 25))) {
            throw std::runtime_error("Decoder window limit failed");
        }
        output = std::make_unique_for_overwrite<uint8_t[]>(streaming ? block : raw);
        if (hint && !streaming) {
            huge(output.get(), raw);
        }
        if (streaming) {
            input = std::make_unique_for_overwrite<uint8_t[]>(block);
        }
    }

    void full(Source &s, uint16_t *dst, int width) {
        auto src = reinterpret_cast<uint8_t *>(dst);
        if (width != gridSide || s.size > raw) {
            if (capacity < s.size) {
                input = std::make_unique_for_overwrite<uint8_t[]>(s.size);
                capacity = s.size;
            }
            src = input.get();
        }
        s.read(src, s.size);
        if (ZSTD_decompressDCtx(ctx.get(), output.get(), raw, src, s.size) != raw) {
            throw std::runtime_error("Grid decode failed");
        }
        Rows rows;
        for (int y = 0; y < gridSide; ++y) {
            rows.restore(output.get() + y * gridSide, output.get() + gridArea + y * gridSide,
                         dst + y * width);
        }
    }

    void stream(Source &s, uint16_t *dst, int width) {
        if (ZSTD_isError(ZSTD_DCtx_reset(ctx.get(), ZSTD_reset_session_only))) {
            throw std::runtime_error("Decoder reset failed");
        }
        ZSTD_inBuffer in{input.get(), 0, 0};
        ZSTD_outBuffer out{output.get(), block, 0};
        Rows rows;
        size_t remain = s.size;
        int line = 0;
        size_t hint = 1;
        while (remain || in.pos < in.size || hint) {
            if (in.pos == in.size && remain) {
                size_t n = std::min(block, remain);
                s.read(input.get(), n);
                in = {input.get(), n, 0};
                remain -= n;
            }
            auto at = in.pos, produced = out.pos;
            hint = ZSTD_decompressStream(ctx.get(), &out, &in);
            if (ZSTD_isError(hint) || (at == in.pos && produced == out.pos)) {
                throw std::runtime_error("Grid stream decode failed");
            }
            if (out.pos == block) {
                if (line >= 2 * gridSide) {
                    throw std::runtime_error("Grid stream too long");
                }
                for (size_t p = 0; p < block; p += gridSide, ++line) {
                    auto row = dst + (line % gridSide) * width;
                    auto lo = reinterpret_cast<uint8_t *>(row) + gridSide;
                    if (line < gridSide) {
                        std::memcpy(lo, output.get() + p, gridSide);
                    } else {
                        rows.restore(lo, output.get() + p, row);
                    }
                }
                out.pos = 0;
            }
        }
        if (out.pos || line != 2 * gridSide) {
            throw std::runtime_error("Grid size mismatch");
        }
    }
};

// The previous eager loader, for comparisons with validated EFH1 assets.
Heights eager(const char *path) {
    Source s(path);
    std::vector<uint8_t> in(s.size), payload(raw);
    s.read(in.data(), in.size());
    if (ZSTD_decompress(payload.data(), raw, in.data(), in.size()) != raw) {
        throw std::runtime_error("Bad source grid");
    }
    Heights decoded(gridArea);
    restore(payload.data(), decoded.data());
    return decoded;
}

Heights eagerAtlas(std::span<const char *const> paths, int cols) {
    if (paths.size() == 1) {
        return eager(paths[0]);
    }
    Heights out(paths.size() * gridArea);
    int w = cols * gridSide;
    for (int k = 0; k < int(paths.size()); ++k) {
        auto src = eager(paths[k]);
        auto dst = out.data() + gridSide * (k / cols * w + k % cols);
        for (int y = 0; y < gridSide; ++y) {
            std::copy_n(src.data() + y * gridSide, gridSide, dst + y * w);
        }
    }
    return out;
}

Heights trial(std::span<const char *const> paths, int cols, int mode, bool trace) {
    Mark clock;
    if (mode == 0) {
        return eagerAtlas(paths, cols);
    }
    if (mode == 5) {
        Terrain t;
        t.load(paths, cols);
        return std::move(t.values);
    }
    bool hint = mode >= 3;
    bool stream = mode == 2 || mode == 4;
    Heights out;
    const auto count = paths.size() * gridArea;
    out.reserve(count);
    if (hint) {
        huge(out.data(), count * 2);
    }
    out.resize(count);
    if (trace) {
        clock.elapsed("allocate");
    }
    Decoder decoder(stream, hint);
    int w = gridSide * cols;
    for (int k = 0; k < int(paths.size()); ++k) {
        auto dst = out.data() + gridSide * (k / cols * w + k % cols);
        Source source(paths[k]);
        if (stream) {
            decoder.stream(source, dst, w);
        } else {
            decoder.full(source, dst, w);
        }
        if (trace) {
            clock.elapsed("tile");
        }
    }
    if (trace) {
        std::fprintf(stderr, "DCtx %zu bytes\n", ZSTD_sizeof_DCtx(decoder.ctx.get()));
    }
    return out;
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 5) {
        std::fprintf(stderr, "usage: resident-decode MODE REPEATS COLUMNS FILE...\n");
        return 2;
    }
    int mode = std::atoi(argv[1]), repeats = std::atoi(argv[2]), cols = std::atoi(argv[3]);
    std::span<const char *const> inputs{argv + 4, size_t(argc - 4)};
    if (mode < 0 || mode > 5 || cols < 1 || cols > 4 || inputs.size() % cols ||
        inputs.size() / cols > 4) {
        return 2;
    }
    for (int i = 0; i < std::max(1, repeats); i++) {
        Mark clock;
        auto t = trial(inputs, cols, mode, repeats < 0);
        clock.elapsed("total");
        if (repeats == 0) {
            if (eagerAtlas(inputs, cols) != t) {
                throw std::runtime_error("Surface mismatch");
            }
            std::fprintf(stderr, "mode %d verified %zu samples\n", mode, t.size());
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 3;
}
