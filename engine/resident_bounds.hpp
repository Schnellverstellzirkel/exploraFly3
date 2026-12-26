#pragma once
#include "patches.hpp"
#if defined(__SSE2__) && (defined(__GNUC__) || defined(__clang__))
#include <immintrin.h>
#endif

namespace fly::resident::bounds {
static_assert(patchSide == 4 && gridSide % 32 == 0 && sizeof(Range) == 4);

// Each five-column leaf shares its last column with the next leaf.
// Carry that column forward after the vertical five-sample reduction.
template <bool clamp = false> inline void columns(Range *dst, const uint16_t *const p[5], int end) {
    auto vertical = [&](int x) {
        if constexpr (clamp) {
            x = std::min(x, end);
        }
        Range span;
        for (int j = 0; j < 5; ++j) {
            span.add(p[j][x]);
        }
        return span;
    };
    Range left = vertical(0);
    for (int i = 0; i < leaves; ++i) {
        auto right = vertical(std::min(end, i * 4 + 4));
        for (int x = i * 4 + 1; x <= i * 4 + 3; ++x) {
            left.add(vertical(x));
        }
        left.add(right);
        dst[i] = left;
        left = right;
    }
}

#if defined(__SSE2__) && (defined(__GNUC__) || defined(__clang__))

struct Strip {
    __m512i lo, hi;
};

__attribute__((target("avx512bw"))) inline Strip vertical(const uint16_t *const p[5], int x) {
    auto a = _mm512_loadu_si512(p[0] + x);
    auto b = _mm512_loadu_si512(p[1] + x);
    auto c = _mm512_loadu_si512(p[2] + x);
    auto d = _mm512_loadu_si512(p[3] + x);
    auto e = _mm512_loadu_si512(p[4] + x);
    auto lo = _mm512_min_epu16(_mm512_min_epu16(a, b), _mm512_min_epu16(c, d));
    auto hi = _mm512_max_epu16(_mm512_max_epu16(a, b), _mm512_max_epu16(c, d));
    return {_mm512_min_epu16(lo, e), _mm512_max_epu16(hi, e)};
}

__attribute__((target("avx512bw"))) inline void horizontal(Range *dst, Strip a, Strip next) {
    // Each 64-bit lane holds four columns. Reduce in place into the
    // low 16 bits and take the fifth column from the next lane.
    auto lo = _mm512_min_epu16(a.lo, _mm512_maskz_srli_epi64(255, a.lo, 16));
    auto hi = _mm512_max_epu16(a.hi, _mm512_maskz_srli_epi64(255, a.hi, 16));
    lo = _mm512_min_epu16(lo, _mm512_maskz_srli_epi64(255, lo, 32));
    hi = _mm512_max_epu16(hi, _mm512_maskz_srli_epi64(255, hi, 32));
    lo = _mm512_min_epu16(lo, _mm512_maskz_alignr_epi64(255, next.lo, a.lo, 1));
    hi = _mm512_max_epu16(hi, _mm512_maskz_alignr_epi64(255, next.hi, a.hi, 1));
    auto pairs = _mm512_mask_blend_epi16(0xaaaaaaaa, lo, _mm512_maskz_slli_epi32(65535, hi, 16));
    auto out = _mm512_maskz_cvtepi64_epi32(255, pairs);
    _mm256_storeu_si256(reinterpret_cast<__m256i *>(dst), out);
}

__attribute__((target("avx512bw"))) inline void wide(Range *dst, const uint16_t *const p[5],
                                                     int end) {
    auto prev = vertical(p, 0);
    for (int x = 32; x < gridSide; x += 32) {
        auto next = vertical(p, x);
        horizontal(dst, prev, next);
        dst += 8;
        prev = next;
    }
    Range edge;
    for (int j = 0; j < 5; ++j) {
        edge.add(p[j][end]);
    }
    horizontal(dst, prev, {_mm512_set1_epi16(edge.lo), _mm512_set1_epi16(edge.hi)});
}

#endif

inline void buildLeaves(const Terrain &field, int x, int y, Range *dst) {
    // At an internal seam include the first sample on the next tile.
    // The global east and north edges clamp to the final stored sample.
    x = std::min(x, field.width - 1);
    const int end = std::min(field.width - 1 - x, gridSide);
    auto reduce = end < gridSide - 1 ? columns<true> : columns<false>;
#if defined(__SSE2__) && (defined(__GNUC__) || defined(__clang__))
    if (end >= gridSide - 1 && __builtin_cpu_supports("avx512bw")) {
        reduce = wide;
    }
#endif
    for (int j = 0; j < leaves; ++j) {
        const uint16_t *rows[5];
        for (int k = 0; k < 5; ++k) {
            rows[k] =
                field.values.data() + x + std::min(field.height - 1, y + j * 4 + k) * field.width;
        }
        reduce(dst, rows, end);
        dst += leaves;
    }
}
} // namespace fly::resident::bounds
