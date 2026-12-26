#pragma once
#include "rearview.hpp"
#include "camera.hpp"

namespace fly::wyvern {
struct RearWindow {
    RearCamera view{};
    uint32_t width{}, height{};

    // Bound the piece of spherical glass visible through this lens.
    // The depth of a spherical patch is bounded by two parallel planes.
    // On either plane a perspective rectangle becomes a quadrilateral.
    // Clip to the union of both, then tighten the sag from that box.
    static RearWindow fit(V3 observer, Axes axes, double tx, double ty, uint32_t w, uint32_t h,
                          uint32_t maxWidth, uint32_t maxHeight) {
        V3 n = mirrorNormal(), r = unit(cross(zenith, n)), u = cross(n, r);
        V3 o = observer - mirrorCentre;
        double height = dot(n, o);
        if (height <= .08 || !w || !h) {
            return {};
        }
        double qx = tx * (1. + 3. / w), qy = ty * (1. + 3. / h);
        std::array<V3, 4> ray;
        int k = 0;
        bool crosses = false;
        for (double x : {-qx, qx}) {
            for (double y : {-qy, qy}) {
                V3 d = axes.forward + axes.right * x + axes.up * y;
                double f = -dot(n, d);
                if (f <= .001) {
                    crosses = true;
                } else {
                    ray[k++] = d / f;
                }
            }
        }
        constexpr double rx = RearCamera::halfLensWidth, ry = RearCamera::halfLensHeight;
        double x0 = -rx - .00045, x1 = -x0, y0 = -ry - .00045, y1 = -y0;
        if (!crosses) {
            auto sag = [](double x, double y) {
                return mirrorRadius - std::sqrt(mirrorRadius * mirrorRadius - x * x - y * y);
            };
            for (int j = 0; j < 3; j++) {
                double a = height + sag(std::clamp(0., x0, x1), std::clamp(0., y0, y1));
                double b = height + sag(std::max(std::abs(x0), std::abs(x1)),
                                        std::max(std::abs(y0), std::abs(y1)));
                double l = 1.e6, q = -1.e6, d = 1.e6, t = -1.e6;
                for (auto direction : ray) {
                    for (double s : {a, b}) {
                        V3 p = o + s * direction;
                        double x = dot(r, p), y = dot(u, p);
                        l = std::min(l, x);
                        q = std::max(q, x);
                        d = std::min(d, y);
                        t = std::max(t, y);
                    }
                }
                x0 = std::max(x0, l);
                x1 = std::min(x1, q);
                y0 = std::max(y0, d);
                y1 = std::min(y1, t);
                if (x0 >= x1 || y0 >= y1) {
                    return {};
                }
            }
        }
        auto rayAt = [&](double x, double y) { return RearCamera::ray(observer, x / rx, y / ry); };
        auto centreRay = rayAt(.5 * (x0 + x1), .5 * (y0 + y1));
        V3 f = centreRay.direction;
        V3 right = unit(cross(f, zenith), east), up = cross(right, f);
        double bx = 0., by = 0., jacobian = 0.;
        for (int i = 0; i < 5; i++) {
            for (int j = 0; j < 5; j++) {
                auto [p, d] = rayAt(std::lerp(x0, x1, i * .25), std::lerp(y0, y1, j * .25));
                double depth = dot(f, d);
                bx = std::max(bx, std::abs(dot(right, d)) / depth);
                by = std::max(by, std::abs(dot(up, d)) / depth);
                // The smaller angular magnification of a convex sphere is
                // 1 + 2 d cos(incidence)/R. Perspective magnifies peripheral
                // screen rays by at most sec²(field angle).
                V3 toward = observer - p;
                V3 normal = n + (p - mirrorCentre) / mirrorRadius;
                double g = 1. + 2. * dot(toward, normal) / mirrorRadius;
                double field = dot(toward, axes.forward);
                jacobian = std::max(jacobian, norm2(toward) / (field * field * g));
            }
        }
        bx = std::max(1.e-5, bx * 1.028);
        by = std::max(1.e-5, by * 1.038);
        double samples = 1.12 * jacobian * h / ty;
        auto align = [](double requested, uint32_t limit) {
            return uint32_t(std::clamp(std::ceil(requested / 16.) * 16., 32., double(limit)));
        };
        uint32_t width = align(samples * bx, maxWidth), heightPx = align(samples * by, maxHeight);
        double aspect = double(width) / heightPx;
        by = std::max(by, bx / aspect);
        bx = by * aspect;
        auto fit = RearCamera::fit(observer);
        return {{fit.centre, {right, f, up}, bx, by}, width, heightPx};
    }
};
} // namespace fly::wyvern
