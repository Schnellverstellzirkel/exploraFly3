#pragma once
#include "camera.hpp"
#include <bit>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#if defined(__SSE2__)
#include <emmintrin.h>
#endif

namespace fly {
// Each 128 m page has 65,536 equal bins per axis. The low 16-bit code
// locates the centre of its bin. Keep the integer subtraction in the shader
// before converting to float, even if the eye is outside the atlas.
inline constexpr int pageMetres = 128;

struct alignas(16) PageEye {
    std::int32_t x, y;
    float dx, dy;
};

static_assert(sizeof(PageEye) == 16);

// In GLSL use vec2((page * 65536 + code) - eyeIndex) / 512. + remainder.
// For eyes and atlas limits in +/- 500 km all intermediate indices and
// differences fit int32. Within 32,768 m each integer delta fits float.
inline PageEye pageEye(Point origin, Point eye) {
    auto split = [](double camera, double base, std::int32_t &index) {
        const double d = camera - base;
        // TwoSum retains the low part of d even for a fractional atlas
        // origin across the world from the eye. Power-of-two pitch is exact.
        const double z = d - camera;
        const double tail = (camera - (d - z)) - (base + z);
        index = std::int32_t(std::floor(d * 512.));
        return float(((index + .5) / 512. - d) - tail);
    };
    PageEye p{};
    p.dx = split(eye.x, origin.x, p.x);
    p.dy = split(eye.y, origin.y, p.y);
    return p;
}

struct PageBounds {
    // Absolute heights before curvature. Include all geometry and motion.
    float minZ{}, maxZ{-1}; // minZ > maxZ denotes an empty page
};

struct PageGrid {
    Point origin{}; // SW corner of page (0,0). Only XY is used.
    int columns{}, rows{};
    std::span<const PageBounds> pages{}; // row major, west to east
    // Optional tighter height envelope enclosing every nonempty page.
    PageBounds heights{-31250.f, 31250.f};
};

namespace page_detail {
struct Plane {
    V3 n;
    double d;
};

// View half-spaces in eye-relative metres, before adding page support.
inline void cameraPlanes(const Camera &camera, double aspect, double guard, Plane (&planes)[5]) {
    const auto lens = camera.lens(aspect);
    const auto f = lens.forward.xyz(), r = lens.right.xyz(), u = lens.up.xyz();
    const double tx = lens.right.w, ty = lens.up.w, ox = lens.offset.x, oy = lens.offset.y;
    auto side = [=](V3 normal, double tangent) {
        return Plane{normal + f * tangent, guard * (1. + std::abs(tangent))};
    };
    planes[0] = {f, guard - lens.forward.w};
    planes[1] = side(r, tx * (1. - ox));
    planes[2] = side(-r, tx * (1. + ox));
    planes[3] = side(-u, ty * (1. - oy));
    planes[4] = side(u, ty * (1. + oy));
}

struct Cut {
    double slope, intercept;
    bool lower;
};

// Project the view volume onto the XY grid. Pair opposite signs of Z
// using positive weights, so a rejected row span can never be rescued by
// height. This also handles vertical views, either roll direction and jitter.
struct Footprint {
    Plane planes[5];
    Cut cuts[11];
    int count{};
    double lowY{}, highY{};
    double half{}, radius{};

    Footprint(const Camera &camera, double aspect, double range, double pad,
              PageBounds global = {-31250, 31250}) {
        // Budget for the float renderer at this scale. Include a point at
        // the farthest corner of any page that can touch the range disc.
        half = pageMetres * .5 + pad;
        radius = range + 0x1p-18 * (range + half);
        const double reach = radius + 2 * std::sqrt(2.) * half;
        constexpr double earth = 6371000.;
        const double drop =
            reach * reach / (earth + std::sqrt(std::max(0., earth * earth - reach * reach)));
        const double maxZ = std::max(std::abs(global.minZ), std::abs(global.maxZ));
        const double guard = 0x1p-18 * (reach + drop + maxZ + std::abs(camera.eye.z));
        cameraPlanes(camera, aspect, guard, planes);
        lowY = -radius - half;
        highY = radius + half;
        auto add = [&](V3 a, double d) {
            const double size = std::abs(a.x) + std::abs(a.y);
            d += half * size;
            if (d >= size * (radius + half)) {
                return;
            }
            if (std::abs(a.x) <= 0x1p-24 * size) {
                d += std::abs(a.x) * (radius + half);
                if (a.y > 0) {
                    lowY = std::max(lowY, -d / a.y);
                } else if (a.y < 0) {
                    highY = std::min(highY, -d / a.y);
                } else if (d < 0) {
                    lowY = highY + 1.;
                }
            } else {
                cuts[count++] = {-a.y / a.x, -d / a.x, a.x > 0};
            }
        };
        // Treat tiny Z coefficients as horizontal by adding their maximum
        // contribution. The per-page tests can then divide by the others.
        // Five cuts against the global height envelope and at most six
        // opposite-sign pairs (2 positive, 3 negative or the converse).
        for (auto &p : planes) {
            if (std::abs(p.n.z) < 0x1p-24) {
                p.d += std::abs(p.n.z) * (maxZ + drop + std::abs(camera.eye.z));
                p.n.z = 0;
            }
        }
        for (auto &p : planes) {
            const double h = (p.n.z >= 0 ? global.maxZ : global.minZ - drop) - camera.eye.z;
            add(p.n, p.d + p.n.z * h);
            if (p.n.z > 0) {
                for (auto &q : planes) {
                    if (q.n.z < 0) {
                        add(q.n * p.n.z - p.n * q.n.z, q.d * p.n.z - p.d * q.n.z);
                    }
                }
            }
        }
        for (auto &p : planes) {
            p.d += half * (std::abs(p.n.x) + std::abs(p.n.y)) - p.n.z * camera.eye.z -
                   std::min(p.n.z, 0.) * drop;
        }
    }

    bool interval(double y, double &lo, double &hi) const {
        const double dy = std::max(0., std::abs(y) - half);
        if (dy > radius) {
            return false;
        }
        hi = half + std::sqrt(std::max(0., radius * radius - dy * dy));
        lo = -hi;
        for (int i = 0; i < count; ++i) {
            const auto &p = cuts[i];
            const double x = p.slope * y + p.intercept;
            if (p.lower) {
                lo = std::max(lo, x);
            } else {
                hi = std::min(hi, x);
            }
        }
        return lo <= hi;
    }
};

#if defined(__SSE2__)
// Four pages per packet. Turn each half-space into an upper bound on
// minZ or on -maxZ so both signs use the same SIMD comparison.
struct HeightChecks {
    struct Bound {
        double a, b, d;
        bool top;
    };

    Bound terms[5];

    explicit HeightChecks(const Footprint &view) {
        for (int k = 0; k < 5; ++k) {
            const auto &p = view.planes[k];
            if (p.n.z == 0.) {
                // Already enforced by the row interval.
                terms[k] = {0., 0., std::numeric_limits<float>::max(), false};
            } else {
                const auto inv = 1. / std::abs(p.n.z);
                terms[k] = {p.n.x * inv, p.n.y * inv, p.d * inv, p.n.z > 0.};
            }
        }
    }

    std::uint64_t mask(const PageBounds *row, int columns, int start, int count, double eyeX,
                       double y) const {
        static_assert(sizeof(PageBounds) == 2 * sizeof(float));
        float intercept[5];
        for (int k = 0; k < 5; ++k) {
            intercept[k] = float(terms[k].b * y + terms[k].d);
        }
        const auto offsets = _mm_setr_ps(0, pageMetres, 2 * pageMetres, 3 * pageMetres);
        std::uint64_t visible = 0;
        for (int k = 0; k < count; k += 4) {
            // Shift the last packet left at the edge, never read beyond a row.
            const auto column = std::min(start + k, columns - 4);
            const auto x =
                _mm_add_ps(offsets, _mm_set1_ps(float((column + .5) * pageMetres - eyeX)));
            __m128 a, b;
            std::memcpy(&a, &row[column], sizeof a);
            std::memcpy(&b, &row[column + 2], sizeof b);
            const auto low = _mm_shuffle_ps(a, b, _MM_SHUFFLE(2, 0, 2, 0));
            const auto high = _mm_shuffle_ps(a, b, _MM_SHUFFLE(3, 1, 3, 1));
            auto pass = _mm_cmple_ps(low, high);
            const __m128 heights[] = {low, _mm_sub_ps(_mm_setzero_ps(), high)};
            for (int m = 0; m < 5; ++m) {
                const auto threshold = _mm_add_ps(_mm_mul_ps(_mm_set1_ps(float(terms[m].a)), x),
                                                  _mm_set1_ps(intercept[m]));
                pass = _mm_and_ps(pass, _mm_cmple_ps(heights[int(terms[m].top)], threshold));
            }
            const auto bits = std::uint32_t(_mm_movemask_ps(pass));
            visible |= std::uint64_t(bits >> (start + k - column)) << k;
        }
        return visible & (~std::uint64_t(0) >> (64 - count));
    }
};
#endif
} // namespace page_detail

// Horizontal range in metres to the closest point of the expanded page.
// xyPad encloses horizontal overhang, including motion. The bounds span must
// cover columns*rows. Emit each candidate once in ascending row-major order.
template <class Emit>
inline void forVisiblePages(const PageGrid &grid, const Camera &camera, double aspect, double range,
                            double xyPad, Emit &&emit) {
    if (grid.columns <= 0 || grid.rows <= 0 || range < 0 || grid.heights.minZ > grid.heights.maxZ) {
        return;
    }
    const page_detail::Footprint view(camera, aspect, range, xyPad, grid.heights);
    if (view.lowY > view.highY) {
        return;
    }
    const V3 eye = camera.eye - grid.origin;
    const auto first = [](double position) {
        return std::max(0, int(std::ceil(position / pageMetres - .5)));
    };
    const auto last = [](double position, int n) {
        return std::min(n - 1, int(std::floor(position / pageMetres - .5)));
    };
    const int bottom = first(eye.y + view.lowY), top = last(eye.y + view.highY, grid.rows);
#if defined(__SSE2__)
    const page_detail::HeightChecks checks(view);
#endif
    for (int j = bottom; j <= top; ++j) {
        const double y = (j + .5) * pageMetres - eye.y;
        double lo, hi;
        if (!view.interval(y, lo, hi)) {
            continue;
        }
        const int west = first(eye.x + lo), eastEnd = last(eye.x + hi, grid.columns);
#if defined(__SSE2__)
        if (grid.columns >= 4) {
            const auto base = std::uint32_t(j) * grid.columns;
            for (int start = west; start <= eastEnd; start += 64) {
                const int count = std::min(eastEnd - start + 1, 64);
                auto visible =
                    checks.mask(grid.pages.data() + base, grid.columns, start, count, eye.x, y);
                while (visible) {
                    emit(base + start + std::countr_zero(visible));
                    visible &= visible - 1;
                }
            }
            continue;
        }
#endif
        double bias[5];
        for (int k = 0; k < 5; ++k) {
            bias[k] = view.planes[k].n.y * y + view.planes[k].d;
        }
        for (int i = west; i <= eastEnd; ++i) {
            const auto index = std::uint32_t(j) * grid.columns + i;
            const auto h = grid.pages[index];
            if (h.minZ > h.maxZ) {
                continue;
            }
            const double x = (i + .5) * pageMetres - eye.x;
            bool visible = true;
            for (int k = 0; k < 5; ++k) {
                const auto n = view.planes[k].n;
                const auto z = n.z >= 0 ? h.maxZ : h.minZ;
                if (n.x * x + n.z * z + bias[k] < 0) {
                    visible = false;
                    break;
                }
            }
            if (visible) {
                emit(index);
            }
        }
    }
}
} // namespace fly
