#pragma once
#include "wyvern.hpp"
#include <array>
#include <span>

namespace fly::wyvern {
double halfHull(double y, double z);
V3 hullSection(double y);
V3 railPoint(double y);
V3 arch(double t);
V3 frontPane(double u, double v);
V3 hoodPoint(double t, double y);
V3 horizontalTail(double x);
V3 verticalTail(double z);

template <size_t Steps, class F> std::array<V3, Steps + 1> curve(F f) {
    std::array<V3, Steps + 1> path;
    for (size_t i = 0; i <= Steps; ++i) {
        path[i] = f(double(i) / Steps);
    }
    return path;
}

// One section vector at each non-uniform station along an axis. Use
// shape-preserving derivatives so a taper never overshoots its stations.
template <size_t N> struct Loft {
    struct Station {
        double u;
        V3 dims;
    };

    std::array<Station, N> stations;
    std::array<V3, N> tangent;

    explicit Loft(std::array<Station, N> samples) : stations(samples) {
        static_assert(N >= 2);
        for (size_t i = 0; i < N; i++) {
            size_t left = i == 0 ? 0 : i - 1, right = i == N - 1 ? N - 2 : i;
            auto slope = [&](size_t k) {
                return (samples[k + 1].dims - samples[k].dims) / (samples[k + 1].u - samples[k].u);
            };
            V3 a = slope(left), b = slope(right);
            double hl = samples[left + 1].u - samples[left].u;
            double hr = samples[right + 1].u - samples[right].u;
            auto average = [&](double l, double r) {
                if (l * r <= 0.) {
                    return 0.;
                }
                return (3 * (hl + hr)) / ((hl + 2 * hr) / l + (hr + 2 * hl) / r);
            };
            tangent[i] = {average(a.x, b.x), average(a.y, b.y), average(a.z, b.z)};
        }
    }

    V3 operator()(double u) const {
        size_t i = 0;
        while (i < N - 2 && stations[i + 1].u < u) {
            i++;
        }
        auto a = stations[i], b = stations[i + 1];
        double d = b.u - a.u;
        double t = std::clamp((u - a.u) / d, 0., 1.);
        double l = 1. - t;
        return a.dims * (l * l * (1 + 2 * t)) + b.dims * (t * t * (1 + 2 * l)) +
               (tangent[i] * l - tangent[i + 1] * t) * (t * l * d);
    }

    // Distribute equal tessellation effort per station interval.
    double position(double t) const {
        double f = std::clamp(t, 0., 1.) * (N - 1);
        auto i = std::min(N - 2, size_t(f));
        return std::lerp(stations[i].u, stations[i + 1].u, f - i);
    }
};

struct Builder : Model {
    float part{}, detail{}, occlusion = 1;

    // The local u,v derivatives determine winding and the outward normal.
    // Evaluate normals on the continuous surface, including welded seams.
    template <class P>
    void patch(Finish finish, int nu, int nv, P point, bool reverse = false, bool wrap = false) {
        uint32_t base = vertices.size();
        for (int j = 0; j <= nv; j++) {
            for (int i = 0; i <= nu; i++) {
                double u = double(i) / nu, v = double(j) / nv;
                V3 p = point(u, v);
                constexpr double h = .00001;
                auto dp = [&](double du, double dv) {
                    double a = wrap ? u + du : std::clamp(u + du, 0., 1.);
                    return point(a, std::clamp(v + dv, 0., 1.));
                };
                // Scale the Jacobian by its parameter step before the
                // degeneracy check. Otherwise millimetre details collapse
                // onto the fallback normal even at regular samples.
                constexpr double scale = .25 / (h * h);
                V3 n = cross(dp(h, 0) - dp(-h, 0), dp(0, h) - dp(0, -h)) * scale;
                if (norm2(n) < 1e-24) {
                    double inward = v < .5 ? h : -h;
                    n = cross(dp(h, inward) - dp(-h, inward), dp(0, h) - dp(0, -h)) * scale;
                }
                n = unit(n, zenith);
                vertices.push_back({pack(p, finish),
                                    pack(reverse ? -n : n, occlusion),
                                    {float(u), float(v), part, detail}});
            }
        }
        grid(base, nu, nv, reverse);
    }

    void grid(uint32_t base, int nu, int nv, bool reverse = false);
    void sweep(Finish m, std::span<const V3> path, V3 reference, double radius, double depth,
               int sides = 12, bool square = false);
    void ellipsoid(Finish m, V3 centre, V3 radii, int sides = 20, int segments = 12);
    void rod(Finish m, V3 a, V3 b, double radius, double endRadius = -1, int sides = 12);
    void box(Finish m, V3 centre, V3 radius, Axes axes = {});
    void tube(Finish m, V3 centre, V3 axis, double radius, double innerRadius, int sides = 32);
    void fuselage();
    void wings();
    void empennage();
    void rotors();
    void exterior();
    void aviator();
    void crew();
    void cockpit();
    void cockpitGlass();
    void glazing();
};
} // namespace fly::wyvern
