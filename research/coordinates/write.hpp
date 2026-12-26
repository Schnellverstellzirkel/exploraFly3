#pragma once
#include "scan.hpp"

// Exact batch writer for the same 96-bit addresses and layout as scan.hpp.
// All three axes use binary64 input. Round to integer ticks before choosing a site.
namespace points::writing {
using namespace layers;
using std::size_t;

namespace detail {
using V = __m512d;
using I = __m512i;
using Mask = __mmask8;

inline V v(double x) {
    return _mm512_set1_pd(x);
}

inline V floor_value(V x) {
    return _mm512_maskz_roundscale_pd(255, x, _MM_FROUND_TO_NEG_INF);
}

inline V magnitude(V p) {
    return _mm512_abs_pd(p);
}

inline V ticks(V p) {
    // Round magnitudes halfway up. The directed add matters just below
    // 0.5 and for odd integers at or above 2^52.
    const auto u = magnitude(p) * v(1 / unit);
    return floor_value(_mm512_add_round_pd(u, v(.5), _MM_FROUND_TO_NEG_INF | _MM_FROUND_NO_EXC));
}

struct Cell {
    V q, r;
};

template <int64_t h> inline Cell cell(V t) {
    constexpr double d = double(2 * h);
    // Bias down by more than either rounding error. We may start in the
    // preceding cell very close to a seam. The exact residual detects this.
    static_assert((double(edge) / (2 * h) + 1) < 0x1p33 && h >= c);
    auto q = floor_value(_mm512_fmadd_pd(t, v(1 / d), v(-0x1p-16)));
    return {q, _mm512_fnmadd_pd(q, v(d), t)};
}

template <int64_t h> inline V score(Cell u, V t) {
    // Along each axis the even and odd distances sum to the gap between
    // the two neighbours. At a face the gap shrinks to edge-last.
    constexpr int64_t last = edge / (2 * h) * (2 * h);
    static_assert(edge - last > 0 && edge - last < h);
    const auto width =
        _mm512_mask_blend_pd(_mm512_cmp_pd_mask(t, v(last), _CMP_GE_OQ), v(h), v(edge - last));
    const auto residual =
        _mm512_mask_sub_pd(u.r, _mm512_cmp_pd_mask(u.r, v(h), _CMP_GE_OQ), u.r, v(2 * h));
    return width * (width - v(2) * magnitude(residual));
}

template <int64_t h> inline V half_index(Cell u, Mask odd) {
    auto cutoff = _mm512_mask_blend_pd(odd, v(h), v(2 * h));
    auto q = _mm512_mask_add_pd(u.q, _mm512_cmp_pd_mask(u.r, cutoff, _CMP_GE_OQ), u.q, v(1));
    return _mm512_mask_add_pd(q + q, odd, q + q, v(1));
}

inline I index(V q, V p, double bias_) {
    // If a tick rounds to zero, the scalar odd-site tie selects -1.
    // Using the unrounded input sign here would get positive sub-ticks wrong.
    auto mag = _mm512_mask_sub_pd(v(bias_) + q, _mm512_cmp_pd_mask(p, v(unit / 2), _CMP_LT_OQ),
                                  v(bias_), q);
    return _mm512_maskz_cvttpd_epi64(255, mag);
}

inline void put8(uint32_t *p, I xx, I y, I z) {
    const auto x = _mm512_maskz_srli_epi64(255, xx, 1);
    const auto mask = _mm512_set1_epi64(xy_count - 1);
    const auto bits = (x & mask) | _mm512_slli_epi64(y & mask, 21) | _mm512_slli_epi64(z, 42);
    const auto bx = _mm512_maskz_srli_epi64(255, xx, 22);
    const auto by = _mm512_maskz_srli_epi64(255, y, 21);
    const auto bz = _mm512_maskz_srli_epi64(255, z, 22);
    const auto block =
        _mm512_add_epi32(bx, _mm512_add_epi32(_mm512_mullo_epi32(by, _mm512_set1_epi32(nx)),
                                              _mm512_mullo_epi32(bz, _mm512_set1_epi32(nx * ny))));
    _mm512_mask_cvtepi64_storeu_epi32(p, 255, block);
    _mm512_mask_cvtepi64_storeu_epi32(p + scan::width, 255, bits);
    _mm512_mask_cvtepi64_storeu_epi32(p + 2 * scan::width, 255,
                                      _mm512_maskz_srli_epi64(255, bits, 32));
}

inline bool compress(const double *p, uint32_t *out) {
    auto x = _mm512_loadu_pd(p), y = _mm512_loadu_pd(p + scan::width),
         z = _mm512_loadu_pd(p + 2 * scan::width);
    Mask ok = _mm512_cmp_pd_mask(magnitude(x), v(limit.x), _CMP_LE_OQ) &
              _mm512_cmp_pd_mask(magnitude(y), v(limit.y), _CMP_LE_OQ) &
              _mm512_cmp_pd_mask(magnitude(z), v(limit.z), _CMP_LE_OQ);
    if (ok != 255) {
        return false;
    }
    auto tx = ticks(x), ty = ticks(y);
    auto cx = cell<a>(tx), cy = cell<2 * b>(ty), cz = cell<c>(ticks(z));
    // score is odd_distance^2 - even_distance^2. Ties choose even.
    auto odd = _mm512_cmp_pd_mask(score<a>(cx, tx) + score<2 * b>(cy, ty), v(0), _CMP_LT_OQ);
    auto i = half_index<a>(cx, odd), j = half_index<2 * b>(cy, odd);
    auto k = _mm512_mask_add_pd(cz.q, _mm512_cmp_pd_mask(cz.r, v(c), _CMP_GE_OQ), cz.q, v(1));
    put8(out, index(i, x, 2 * bias.x), index(j, y, bias.y), index(k, z, bias.z));
    return true;
}
} // namespace detail

// Use disjoint 3*n buffers. Invalid input throws, leaving a partial prefix
// in the output, which the caller must discard.
[[gnu::noinline]] inline void encode(const double *__restrict__ in, uint32_t *__restrict__ out,
                                     size_t n) {
    const size_t bulk = n / scan::width * scan::width;
#ifdef __clang__
#pragma clang loop unroll(disable)
#endif
    for (size_t t = 0; t < bulk; t += scan::width) {
        for (size_t j = 0; j < scan::width; j += 8) {
            if (!detail::compress(in + 3 * t + j, out + 3 * t + j)) {
                throw std::out_of_range("outside the experimental box");
            }
        }
    }
    for (size_t i = bulk; i < n; ++i) {
        auto p = store(scan::get(in, n, i));
        scan::put(out, n, i, p.block, p.lo, p.hi);
    }
}
} // namespace points::writing
