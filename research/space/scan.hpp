#pragma once
#include "frame.hpp"
#include <type_traits>

// The research SIMD kernels use the same ISA as the preceding coordinate
// experiment. Building without it selects the portable scalar code below.
#if defined(__AVX512F__) && defined(__AVX512DQ__) && defined(__AVX512VL__) &&                      \
    defined(__AVX512VBMI2__)
#include "../coordinates/scan.hpp"
#define LOCAL_PACKET_SIMD 1
#endif

namespace local {
namespace detail {
template <class T> inline void store(T *p, size_t stride, V3 v) {
    p[0] = T(v.x);
    p[stride] = T(v.y);
    p[2 * stride] = T(v.z);
}

#ifdef LOCAL_PACKET_SIMD
namespace old = points::scan::detail;
using D = __m512d;
using F = __m512;
using old::as_double;
using old::load;
using old::mul_add;
using old::splat;
static_assert(lanes == points::scan::width);

inline D dot8(V3 a, D x, D y, D z) {
    return mul_add(z, a.z, mul_add(y, a.y, _mm512_mul_pd(x, splat(a.x))));
}

template <Space S, bool stream, class T>
inline void save8(const Axes &axes, T *out, D x, D y, D z) {
    if constexpr (S == Space::offset) {
        old::write<stream>(out, x);
        old::write<stream>(out + lanes, y);
        old::write<stream>(out + 2 * lanes, z);
    } else {
        old::write<stream>(out, dot8(axes.right, x, y, z));
        old::write<stream>(out + lanes, dot8(axes.forward, x, y, z));
        old::write<stream>(out + 2 * lanes, dot8(axes.up, x, y, z));
    }
}

// Decode arbitrary addresses using the two independent quotients from
// ../coordinates/scan.hpp. Skip temporary displacement storage entirely.
template <Space S, bool stream, class T>
inline void general8(const Camera &c, const uint32_t *p, T *out) {
    const auto k = old::unpack(p);
    const auto block = _mm512_maskz_cvtepu32_pd(0xff, load(p));
    const auto row = old::quotient<grid::nx, old::row_bias>(block);
    const auto bz = old::quotient<grid::nx * grid::ny, grid::nz / 2>(block);
    const auto bx = mul_add(row, -grid::nx, block - splat(old::block_bias));
    const auto by = mul_add(bz, -grid::ny, row);
    const auto x = mul_add(bx, extent.x, as_double(k.x));
    const auto y =
        mul_add(by, extent.y, as_double(_mm256_sub_epi32(k.y, _mm256_set1_epi32(1 << 20))));
    const auto z = mul_add(bz, extent.z, as_double(k.z));
    save8<S, stream>(c.axes, out, old::relative(x, pitch.x, points::limit.x, c.eye.x),
                     old::relative(y, pitch.y, points::limit.y, c.eye.y),
                     old::relative(z, pitch.z, points::limit.z, c.eye.z));
}

template <bool clip>
inline D shifted(__m256i local, int64_t base, double step, double remainder, double limit,
                 double eye) {
    const auto v = mul_add(as_double(local) + splat(double(base)), step, splat(remainder));
    if constexpr (clip) {
        return _mm512_maskz_max_pd(0xff, splat(-limit - eye),
                                   _mm512_maskz_min_pd(0xff, splat(limit - eye), v));
    }
    return v;
}

template <Space S, bool stream, bool clip, class T>
inline void exact8(const Camera &c, const Pivot &origin, Index b, const uint32_t *p, T *out) {
    const auto low = load(p), high = load(p + lanes), mask = _mm256_set1_epi32((1 << 21) - 1);
    const auto y = _mm256_and_si256(_mm256_shrdi_epi32(low, high, 21), mask);
    const auto x = _mm256_add_epi32(_mm256_slli_epi32(_mm256_and_si256(low, mask), 1),
                                    _mm256_and_si256(y, _mm256_set1_epi32(1)));
    const auto z = _mm256_srli_epi32(high, 10);
    const auto r = origin.remainder;
    save8<S, stream>(c.axes, out, shifted<clip>(x, b.x, pitch.x, r.x, points::limit.x, c.eye.x),
                     shifted<clip>(y, b.y, pitch.y, r.y, points::limit.y, c.eye.y),
                     shifted<clip>(z, b.z, pitch.z, r.z, points::limit.z, c.eye.z));
}

inline F add_index(__m512i k, int64_t b) {
    return _mm512_maskz_cvtepi32_ps(0xffff, k) + _mm512_set1_ps(float(b));
}

inline F line16(F x, float a, F b) {
    return _mm512_fmadd_ps(x, _mm512_set1_ps(a), b);
}

inline F dot16(fly::F4 a, F x, F y, F z) {
    return line16(z, a.z, line16(y, a.y, line16(x, a.x, _mm512_set1_ps(a.w))));
}

template <bool stream> inline void save16(float *out, F v) {
    if constexpr (stream) {
        _mm512_stream_ps(out, v);
    } else {
        _mm512_storeu_ps(out, v);
    }
}

template <Space S, bool stream>
inline void display16(const Folded &frame, const Pivot &origin, Index b, const uint32_t *p,
                      float *out) {
    const auto lo = _mm512_loadu_si512(p), hi = _mm512_loadu_si512(p + lanes);
    const auto mask = _mm512_set1_epi32((1 << 21) - 1);
    const auto j = _mm512_and_si512(_mm512_shrdi_epi32(lo, hi, 21), mask);
    const auto i = _mm512_add_epi32(_mm512_maskz_slli_epi32(0xffff, _mm512_and_si512(lo, mask), 1),
                                    _mm512_and_si512(j, _mm512_set1_epi32(1)));
    const auto k = _mm512_maskz_srli_epi32(0xffff, hi, 10);
    const auto x = add_index(i, b.x), y = add_index(j, b.y), z = add_index(k, b.z);
    if constexpr (S == Space::offset) {
        const auto r = origin.remainder;
        save16<stream>(out, line16(x, float(pitch.x), _mm512_set1_ps(float(r.x))));
        save16<stream>(out + lanes, line16(y, float(pitch.y), _mm512_set1_ps(float(r.y))));
        save16<stream>(out + 2 * lanes, line16(z, float(pitch.z), _mm512_set1_ps(float(r.z))));
    } else {
        save16<stream>(out, dot16(frame.right, x, y, z));
        save16<stream>(out + lanes, dot16(frame.forward, x, y, z));
        save16<stream>(out + 2 * lanes, dot16(frame.up, x, y, z));
    }
}
#endif
} // namespace detail

// Three arrays per packet. T is float or double. Use non-overlapping arrays
// and finite input. For streaming stores align output to 64 bytes.
template <Space S, bool stream = false, class In, class T>
[[gnu::noinline]] void scan(const Camera &c, const In *__restrict__ in, T *__restrict__ out,
                            size_t n) {
    constexpr bool addresses = std::is_same_v<In, uint32_t>;
    static_assert(addresses || std::is_same_v<In, double>);
    static_assert(!addresses || S != Space::vector);
    static_assert(std::is_same_v<T, float> || std::is_same_v<T, double>);
    size_t i = 0;
#ifdef LOCAL_PACKET_SIMD
    for (; i + lanes <= n; i += lanes) {
        for (size_t j = 0; j < lanes; j += 8) {
            const auto *p = in + 3 * i + j;
            auto *q = out + 3 * i + j;
            if constexpr (addresses) {
                detail::general8<S, stream>(c, p, q);
            } else {
                auto x = _mm512_loadu_pd(p), y = _mm512_loadu_pd(p + lanes),
                     z = _mm512_loadu_pd(p + 2 * lanes);
                if constexpr (S != Space::vector) {
                    x -= detail::splat(c.eye.x);
                    y -= detail::splat(c.eye.y);
                    z -= detail::splat(c.eye.z);
                }
                detail::save8<S, stream>(c.axes, q, x, y, z);
            }
        }
    }
#endif
    for (; i < n; i += lanes) {
        const auto stride = std::min(lanes, n - i);
        for (size_t j = 0; j < stride; ++j) {
            const auto *p = in + 3 * i + j;
            auto *q = out + 3 * i + j;
            if constexpr (addresses) {
                detail::store(q, stride,
                              locate<S>(c, local::restore({p[0], p[stride], p[2 * stride]})));
            } else if constexpr (S == Space::vector) {
                detail::store(q, stride, rotate(c.axes, {p[0], p[stride], p[2 * stride]}));
            } else {
                detail::store(q, stride, locate<S>(c, {p[0], p[stride], p[2 * stride]}));
            }
        }
    }
#ifdef LOCAL_PACKET_SIMD
    if constexpr (stream) {
        _mm_sfence();
    }
#endif
}

// Each group has a valid block number and nondecreasing exclusive end.
// For streaming stores align output to 64 bytes and start each group on
// a 16-point boundary. The last group and ordinary stores allow any size.
template <Space S, bool display = false, bool stream = false, class T>
[[gnu::noinline]] void grouped(const Camera &c, std::span<const Group> groups,
                               const uint32_t *__restrict__ in, T *__restrict__ out) {
    static_assert(S != Space::vector);
    static_assert(std::is_same_v<T, float> || (!display && std::is_same_v<T, double>));
    constexpr bool canFloat = S == Space::offset && std::is_same_v<T, float>;
    const Pivot pivot(c.eye);
    const Folded frame(c, pivot);
    const bool phase = canFloat && pivot.floatPhase();
    size_t first = 0;
    for (auto g : groups) {
        const Index origin = start(g.block), b = pivot.base(origin);
        const bool inside = interior(origin);
        const bool fast = inside && (display || (phase && Pivot::near(b)));
        size_t i = first;
#ifdef LOCAL_PACKET_SIMD
        if constexpr (display || canFloat) {
            if (fast) {
                for (; i + lanes <= g.end; i += lanes) {
                    detail::display16<S, stream>(frame, pivot, b, in + 2 * i, out + 3 * i);
                }
            }
        }
        const auto exact = [&]<bool clip>() {
            for (; i + lanes <= g.end; i += lanes) {
                for (size_t j = 0; j < lanes; j += 8) {
                    detail::exact8<S, stream, clip>(c, pivot, b, in + 2 * i + j, out + 3 * i + j);
                }
            }
        };
        if (inside) {
            if constexpr (!display) {
                exact.template operator()<false>();
            }
        } else {
            exact.template operator()<true>();
        }
#endif
        for (; i < g.end; i += lanes) {
            const size_t stride = std::min(lanes, g.end - i);
            for (size_t j = 0; j < stride; ++j) {
                const auto *p = in + 2 * i + j;
                const Address a{g.block, p[0], p[stride]};
                V3 v;
                if (fast) {
                    v = frame.display<S>(pivot, b, low(a));
                } else if (inside) {
                    v = convert<S>(c, pivot.exact(b, low(a)));
                } else {
                    v = locate<S>(c, local::restore(a));
                }
                detail::store(out + 3 * i + j, stride, v);
            }
        }
        first = g.end;
    }
#ifdef LOCAL_PACKET_SIMD
    if constexpr (stream) {
        _mm_sfence();
    }
#endif
}
} // namespace local

#undef LOCAL_PACKET_SIMD
