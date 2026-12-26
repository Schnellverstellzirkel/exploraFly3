// Orthographic or perspective silhouette intersection at subpixel precision.
// For a projected triangle a scanline's extrema lie on the projected edges.
// A union of triangles therefore only needs its unique edges. No z-buffer,
// backface, pixel-center quantization, signed-distance transform or image edit.
#include <algorithm>
#include <cstdint>
#include <limits>

// Input uv and ij hold two doubles and two uint32 per row, respectively.
// onU = 0 queries v(u), onU = 1 queries u(v). q must be sorted ascending.
// The caller chooses min or max via sign = -1 or +1. Empty cuts are infinite.
// Return each winning edge for fast local differentiation of the support.
extern "C" void envelope_active(const double *uv, const uint32_t *ij, int n, int onU,
                                const double *q, int m, int sign, double *out, uint32_t *winner) {
    if (m < 1) {
        return;
    }
    std::fill_n(out, m, -sign * std::numeric_limits<double>::infinity());
    std::fill_n(winner, m, 0u);
    for (int k = 0; k < n; ++k) {
        auto a = uv + 2 * ij[2 * k], b = uv + 2 * ij[2 * k + 1];
        if (a[onU] > b[onU]) {
            std::swap(a, b);
        }
        double lo = a[onU], hi = b[onU];
        if (hi < q[0] || lo > q[m - 1]) {
            continue;
        }
        int j = std::lower_bound(q, q + m, lo) - q;
        double l = a[1 - onU], r = b[1 - onU];
        auto offer = [&](double value) {
            if (sign * value > sign * out[j]) {
                out[j] = value;
                winner[j] = k;
            }
        };
        if (hi == lo) {
            for (; j < m && q[j] == hi; ++j) {
                offer(l);
                offer(r);
            }
        } else {
            for (; j < m && q[j] <= hi; ++j) {
                offer(l + (r - l) * ((q[j] - lo) / (hi - lo)));
            }
        }
    }
}

// Project marked chart coordinates (u,v) back onto the real triangle skin.
// The third ordinate is depth, e.g. z for a wing marking or x for a hull
// marking. The sign selects one side of a closed mesh. A hole remains empty.
extern "C" void chart_surface(const double *uvw, const uint32_t *tri, int n, const double *q, int m,
                              int sign, double *out) {
    if (m < 1) {
        return;
    }
    auto left = q[0], right = q[0], bottom = q[1], top = q[1];
    for (int j = 1; j < m; ++j) {
        left = std::min(left, q[2 * j]);
        right = std::max(right, q[2 * j]);
        bottom = std::min(bottom, q[2 * j + 1]);
        top = std::max(top, q[2 * j + 1]);
    }
    std::fill_n(out, m, -sign * std::numeric_limits<double>::infinity());
    for (int i = 0; i < n; ++i) {
        const auto *a = uvw + 3 * tri[3 * i];
        const auto *b = uvw + 3 * tri[3 * i + 1];
        const auto *c = uvw + 3 * tri[3 * i + 2];
        double lo = std::min({a[0], b[0], c[0]}), hi = std::max({a[0], b[0], c[0]});
        if (hi < left || lo > right) {
            continue;
        }
        double low = std::min({a[1], b[1], c[1]}), high = std::max({a[1], b[1], c[1]});
        if (high < bottom || low > top) {
            continue;
        }
        double bu = b[0] - a[0], bv = b[1] - a[1];
        double cu = c[0] - a[0], cv = c[1] - a[1];
        double area = bu * cv - bv * cu;
        if (area == 0) {
            continue;
        }
        double s = 1. / area;
        for (int j = 0; j < m; ++j) {
            double u = q[2 * j], v = q[2 * j + 1];
            if (u < lo || u > hi || v < low || v > high) {
                continue;
            }
            double x = u - a[0], y = v - a[1];
            double wb = (x * cv - y * cu) * s, wc = (y * bu - x * bv) * s;
            constexpr double eps = 1e-12;
            if (wb >= -eps && wc >= -eps && wb + wc <= 1. + eps) {
                double w = a[2] + wb * (b[2] - a[2]) + wc * (c[2] - a[2]);
                if (sign * w > sign * out[j]) {
                    out[j] = w;
                }
            }
        }
    }
}
