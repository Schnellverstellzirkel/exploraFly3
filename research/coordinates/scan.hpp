#pragma once
#include "layers.hpp"
#include <cstddef>
#include <type_traits>

#if defined(__AVX512F__) && defined(__AVX512DQ__) && defined(__AVX512VL__) &&                      \
    defined(__AVX512VBMI2__)
#include <immintrin.h>
#else
#error "scan.hpp needs AVX-512 F, DQ, VL and VBMI2. Use layers.hpp on other CPUs."
#endif

// The same three words as layers::Address. Store up to 16 block numbers,
// then their low words, then their high words. The last group is unpadded.
// Use the same layout for X, Y, Z of both the baseline and the result.
namespace points::scan {
using std::size_t;
constexpr size_t width = 16;

template <class T, class U> inline void put(T *data, size_t count, size_t i, U x, U y, U z) {
    const auto first = i / width * width;
    const auto stride = std::min(width, count - first);
    auto *p = data + 3 * first + i % width;
    p[0] = T(x);
    p[stride] = T(y);
    p[2 * stride] = T(z);
}

template <class T> inline XYZ<T> get(const T *data, size_t count, size_t i) {
    const auto first = i / width * width;
    const auto stride = std::min(width, count - first);
    const auto *p = data + 3 * first + i % width;
    return {p[0], p[stride], p[2 * stride]};
}

namespace detail {
using namespace layers;
using D = __m512d;
using I = __m256i;

inline D splat(double x) {
    return _mm512_set1_pd(x);
}

inline I load(const uint32_t *p) {
    return _mm256_loadu_si256(reinterpret_cast<const I *>(p));
}

inline D as_double(I x) {
    return _mm512_maskz_cvtepi32_pd(0xff, x);
}

inline D mul_add(D x, double y, D z) {
    return _mm512_fmadd_pd(x, splat(y), z);
}

template <bool stream, class T> inline void write(T *out, D x) {
    if constexpr (std::is_same_v<T, double>) {
        if constexpr (stream) {
            _mm512_stream_pd(out, x);
        } else {
            _mm512_storeu_pd(out, x);
        }
    } else {
        static_assert(std::is_same_v<T, float>);
        const auto v = _mm512_maskz_cvtpd_ps(0xff, x);
        if constexpr (stream) {
            _mm256_stream_ps(out, v);
        } else {
            _mm256_storeu_ps(out, v);
        }
    }
}

// The low bits describe X half-steps, whole rows and whole height layers.
// Y's lowest bit supplies X's stagger. No parity adjustment at a block seam.
struct Low {
    I x, y, z;
};

template <size_t stride = 1> inline Low unpack(const uint32_t *p) {
    const I lo = load(p + stride * width), hi = load(p + stride * 2 * width);
    const I mask = _mm256_set1_epi32((1 << 21) - 1);
    const I ix = _mm256_and_si256(lo, mask);
    const I iy = _mm256_and_si256(_mm256_shrdi_epi32(lo, hi, 21), mask);
    const I parity = _mm256_and_si256(iy, _mm256_set1_epi32(1));
    return {_mm256_add_epi32(_mm256_add_epi32(ix, ix), parity), iy, _mm256_srli_epi32(hi, 10)};
}

constexpr auto row_bias = ny * (nz / 2) + ny / 2;
constexpr auto block_bias = nx * row_bias + nx / 2;
static_assert(nx % 2 == 0 && ny % 2 == 1 && nz % 2 == 0);
static_assert(2 * bias.x * a < (int64_t{1} << 53) && 2 * bias.y * b < (int64_t{1} << 53) &&
              2 * bias.z * c < (int64_t{1} << 53));

// Center each integer block in its unit interval before dividing. Neither
// reciprocal approximation can cross a quotient boundary. See scan.md.
template <int64_t divisor, int64_t center> inline D quotient(D block) {
    return _mm512_maskz_roundscale_pd(
        0xff, mul_add(block, 1.0 / divisor, splat(0.5 / divisor - center)), _MM_FROUND_TO_NEG_INF);
}

// VRANGEPD 0x02 takes the smaller magnitude with the sign of the first
// argument. Clamp before subtracting the reference, just as in restore().
inline D relative(D index, double scale, double bound, double ref) {
    return _mm512_maskz_range_pd(0xff, _mm512_mul_pd(index, splat(scale)), splat(bound), 0x02) -
           splat(ref);
}

// The unbounded product is exact. For float output the two monotone
// roundings preserve order, so clamp the result to the rounded endpoints.
template <bool stream, class T>
inline void save(T *out, D index, double scale, double bound, double ref) {
    if constexpr (std::is_same_v<T, float>) {
        const auto u =
            _mm512_maskz_cvtpd_ps(0xff, _mm512_fmsub_pd(index, splat(scale), splat(ref)));
        const auto v = _mm256_max_ps(_mm256_set1_ps(float(-bound - ref)),
                                     _mm256_min_ps(_mm256_set1_ps(float(bound - ref)), u));
        if constexpr (stream) {
            _mm256_stream_ps(out, v);
        } else {
            _mm256_storeu_ps(out, v);
        }
    } else {
        write<stream>(out, relative(index, scale, bound, ref));
    }
}

// Only the padding control changes stride. One load still reads eight words.
template <bool stream, size_t stride = 1, class T>
inline void general(const uint32_t *__restrict__ p, T *__restrict__ out, size_t groups, Point ref) {
#ifdef __clang__
#pragma clang loop unroll(disable)
#endif
    for (size_t t = 0; t < groups; ++t, p += stride * 3 * width, out += 3 * width) {
        for (size_t j = 0; j < width; j += 8) {
            const auto low = unpack<stride>(p + stride * j);
            const auto block = _mm512_maskz_cvtepu32_pd(0xff, load(p + stride * j));
            const auto row = quotient<nx, row_bias>(block);
            const auto bz = quotient<nx * ny, nz / 2>(block);
            const auto bx = mul_add(row, -nx, block - splat(block_bias));
            const auto by = mul_add(bz, -ny, row);
            const auto x = mul_add(bx, 2 * xy_count, as_double(low.x));
            const auto y = mul_add(by, xy_count,
                                   as_double(_mm256_sub_epi32(low.y, _mm256_set1_epi32(1 << 20))));
            const auto z = mul_add(bz, z_count, as_double(low.z));
            save<stream>(out + j, x, a * unit, limit.x, ref.x);
            save<stream>(out + width + j, y, 2 * b * unit, limit.y, ref.y);
            save<stream>(out + 2 * width + j, z, 2 * c * unit, limit.z, ref.z);
        }
    }
}

// A run of equal block numbers can reuse one origin. Verify all lanes and
// leave outer blocks to the general decoder so no face clamp can be lost.
inline bool interior(Index i) {
    static_assert(2 * (bias.x - xy_count) * a < edge && 2 * (bias.y - xy_count) * b < edge &&
                  2 * (bias.z - z_count) * c < top);
    return i.x > -bias.x && i.x + xy_count < bias.x && i.y > -bias.y && i.y + xy_count < bias.y &&
           i.z > -bias.z && i.z + z_count < bias.z;
}

// Knuth TwoSum on (x, -y). The two terms in the residual must cancel.
// Do not reassociate an inexact subtraction with the local displacement.
inline bool subtract_exactly(double x, double y) {
    const auto t = x - y;
    const auto z = t - x;
    return (x - (t - z)) == (y + z);
}

// All block origins lie on this grid. At most 2^24 steps of this size
// fit exactly in a float. See scan.md for the single-rounding argument.
constexpr double origin_step = 0x1p-13;
constexpr double exact_span = 0x1p24 * origin_step;
static_assert(xy_count * unit == origin_step && z_count == 2 * xy_count);

inline bool aligned(double v) {
    return v / origin_step == std::nearbyint(v / origin_step);
}

template <bool stream> inline void fast_write(float *p, __m512i v, float step, __m512 base) {
    const auto value =
        _mm512_fmadd_ps(_mm512_maskz_cvtepi32_ps(0xffff, v), _mm512_set1_ps(step), base);
    if constexpr (stream) {
        _mm512_stream_ps(p, value);
    } else {
        _mm512_storeu_ps(p, value);
    }
}

template <bool stream, bool float_math, class T>
[[gnu::noinline]] size_t same_blocks(const uint32_t *__restrict__ p, T *__restrict__ out,
                                     size_t groups, Point ref) {
    // No valid block uses this value. Check the cached one first.
    uint32_t previous = ~uint32_t{0};
    __m512 fx{}, fy{}, fz{};
    D dx{}, dy{}, dz{};
    for (size_t t = 0; t < groups; ++t, p += 3 * width, out += 3 * width) {
        const auto ids = _mm512_loadu_si512(p);
        if (_mm512_cmpneq_epu32_mask(_mm512_set1_epi32(signed_bits(previous)), ids)) {
            const auto id = p[0];
            if (_mm512_cmpneq_epu32_mask(_mm512_set1_epi32(signed_bits(id)), ids)) {
                return t;
            }
            const Index start = block_origin(id);
            if (!interior(start)) {
                return t;
            }
            const Point origin = position({2 * start.x * a, 2 * start.y * b, 2 * start.z * c});
            const Point base = origin - ref;
            if constexpr (float_math) {
                if (std::abs(base.x) > exact_span || std::abs(base.y) > exact_span ||
                    std::abs(base.z) > exact_span) {
                    return t;
                }
                fx = _mm512_set1_ps(float(base.x));
                fy = _mm512_set1_ps(float(base.y));
                fz = _mm512_set1_ps(float(base.z));
            } else if (!subtract_exactly(origin.x, ref.x) || !subtract_exactly(origin.y, ref.y) ||
                       !subtract_exactly(origin.z, ref.z)) {
                return t;
            } else {
                dx = splat(base.x);
                dy = splat(base.y);
                dz = splat(base.z);
            }
            previous = id;
        }
        if constexpr (float_math) {
            const auto lo = _mm512_loadu_si512(p + width), hi = _mm512_loadu_si512(p + 2 * width);
            const auto mask = _mm512_set1_epi32((1 << 21) - 1);
            const auto ix = _mm512_and_si512(lo, mask);
            const auto y = _mm512_and_si512(_mm512_shrdi_epi32(lo, hi, 21), mask);
            const auto x = _mm512_add_epi32(_mm512_add_epi32(ix, ix),
                                            _mm512_and_si512(y, _mm512_set1_epi32(1)));
            const auto z = _mm512_maskz_srli_epi32(0xffff, hi, 10);
            fast_write<stream>(out, x, a * unit, fx);
            fast_write<stream>(out + width, y, 2 * b * unit, fy);
            fast_write<stream>(out + 2 * width, z, 2 * c * unit, fz);
        } else {
            for (size_t j = 0; j < width; j += 8) {
                auto low = unpack(p + j);
                write<stream>(out + j, mul_add(as_double(low.x), a * unit, dx));
                write<stream>(out + width + j, mul_add(as_double(low.y), 2 * b * unit, dy));
                write<stream>(out + 2 * width + j, mul_add(as_double(low.z), 2 * c * unit, dz));
            }
        }
    }
    return groups;
}
} // namespace detail

// Both kernels read and write 3*count elements in disjoint buffers.
// Streaming stores require a 64-byte aligned output. Use valid addresses,
// a finite reference in the box, IEEE round-to-nearest and no fast math.
template <bool stream, class T>
[[gnu::noinline]] void packed(const uint32_t *__restrict__ in, T *__restrict__ out, size_t count,
                              Point ref) {
    const size_t groups = count / width;
    // Retry the shared origin periodically so one mixed tile or boundary
    // point cannot force the remainder of a long scan onto the general path.
    constexpr size_t chunk = 256;
    for (size_t g = 0; g < groups; g += chunk) {
        const auto batch = std::min(chunk, groups - g);
        const auto *src = in + 3 * width * g;
        auto *dst = out + 3 * width * g;
        size_t done = 0;
        if constexpr (std::is_same_v<T, float>) {
            if (detail::aligned(ref.x) && detail::aligned(ref.y) && detail::aligned(ref.z)) {
                done = detail::same_blocks<stream, true>(src, dst, batch, ref);
            }
        }
        if (done < batch) {
            done += detail::same_blocks<stream, false>(src + 3 * width * done,
                                                       dst + 3 * width * done, batch - done, ref);
        }
        if (done < batch) {
            detail::general<stream>(src + 3 * width * done, dst + 3 * width * done, batch - done,
                                    ref);
        }
    }
    for (size_t i = groups * width; i < count; ++i) {
        const auto [block, lo, hi] = get(in, count, i);
        const auto d = layers::restore({block, lo, hi}) - ref;
        put(out, count, i, d.x, d.y, d.z);
    }
    if constexpr (stream) {
        _mm_sfence();
    }
}

template <bool stream, class T>
[[gnu::noinline]] void doubles(const double *__restrict__ in, T *__restrict__ out, size_t count,
                               Point ref) {
    using namespace detail;
    const size_t groups = count / width;
    for (size_t t = 0; t < groups; ++t) {
        for (size_t j = 3 * width * t; j < 3 * width * t + width; j += 8) {
            write<stream>(out + j, _mm512_loadu_pd(in + j) - splat(ref.x));
            write<stream>(out + width + j, _mm512_loadu_pd(in + width + j) - splat(ref.y));
            write<stream>(out + 2 * width + j, _mm512_loadu_pd(in + 2 * width + j) - splat(ref.z));
        }
    }
    for (size_t i = groups * width; i < count; ++i) {
        const auto d = get(in, count, i) - ref;
        put(out, count, i, d.x, d.y, d.z);
    }
    if constexpr (stream) {
        _mm_sfence();
    }
}
} // namespace points::scan
