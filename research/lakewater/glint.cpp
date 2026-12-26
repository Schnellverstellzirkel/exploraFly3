// Compare the local solar response to a finite-source quadrature.
// Wind is along x. No terrain, camera response, cloud or lens model.
#include "space.hpp"

#include <array>
#include <cstdio>

namespace {
using namespace fly;
constexpr double radius = .00465;

double sq(double x) {
    return x * x;
}

double fresnel(double c) {
    double water = std::sqrt(1. - (1. - c * c) * 9. / 16.);
    double p = (4. * c - 3. * water) / (4. * c + 3. * water);
    double s = (3. * c - 4. * water) / (3. * c + 4. * water);
    return .5 * (s * s + p * p);
}

double smooth(double t) {
    t = std::clamp(t, 0., 1.);
    return t * t * (3. - 2. * t);
}

struct Surface {
    V3 slope, n, v;
    double nv, mss;
    V3 specular;

    Surface(V3 gradient, V3 view, double variance)
        : slope(gradient), n(unit(zenith - gradient)), v(view), nv(dot(v, n)), mss(variance),
          specular(2. * nv * n - v) {}

    double smith(V3 w, bool approx) const {
        double p = dot(n, w) / n.z;
        if (p <= 0.) {
            return 0.;
        }
        double a = p / std::sqrt(std::max(1.e-20, mss * (1.47 * sq(w.x) + .53 * sq(w.y))));
        if (approx) {
            return a >= 1.6 ? 1. : ((3.535 + 2.181 * a) * a) / (1. + a * (2.276 + 2.577 * a));
        }
        if (a > 6.) {
            return 1.;
        }
        return 2. / (1. + std::erf(a) + std::exp(-a * a) / (std::sqrt(pi) * a));
    }

    // The projected area of a microfacet is along world +Z. This direct
    // formula converts the density on the slope plane to solid angle.
    double point(V3 l) const {
        if (dot(n, l) <= 0.) {
            return 0.;
        }
        V3 h = unit(l + v);
        if (h.z <= 0.) {
            return 0.;
        }
        V3 offset = h / h.z + slope;
        double a2 = 1.47 * mss, b2 = .53 * mss;
        double pdf = std::exp(-sq(offset.x) / a2 - sq(offset.y) / b2) / (pi * std::sqrt(a2 * b2));
        return pdf * n.z / sq(sq(h.z)) * fresnel(dot(h, v)) * smith(l, false) * smith(v, false) /
               (4. * nv);
    }

    // Integrate over light directions for rough water and microfacet slopes
    // on smooth water, where the direct peak is narrower than the sun.
    template <int samples> struct Quadrature {
        std::array<V3, samples> rays;
        std::array<double, samples> weights;
        bool smooth;
        const Surface &surface;

        Quadrature(const Surface &s) : smooth(s.mss < .1 * sq(radius)), surface(s) {
            double cs = std::cos(radius);
            for (int i = 0; i < samples; i++) {
                double phi = 2.399963229728653 * i;
                double u = (i + .5) / samples;
                double c = std::cos(phi), d = std::sin(phi);
                if (smooth) {
                    double r = std::sqrt(-s.mss * std::log(u));
                    V3 offset{std::sqrt(1.47) * r * c, std::sqrt(.53) * r * d, 0.};
                    V3 h = unit(zenith - s.slope - offset);
                    double vh = dot(h, s.v);
                    V3 l = 2. * vh * h - s.v;
                    rays[i] = l;
                    weights[i] = s.n.z * vh * s.smith(l, false) * s.smith(s.v, false) *
                                 fresnel(vh) / (s.nv * h.z * pi * sq(std::sin(radius)) * samples);
                } else {
                    double z = 1. - u * (1. - cs), r = std::sqrt(1. - z * z);
                    rays[i] = {r * c, r * d, z};
                    weights[i] = 2. / ((1. + cs) * samples);
                }
            }
        }

        double operator()(V3 l) const {
            double result = 0.;
            if (smooth) {
                for (int i = 0; i < samples; i++) {
                    if (dot(l, rays[i]) >= std::cos(radius)) {
                        result += weights[i];
                    }
                }
            } else {
                V3 tangent = unit(cross(l, zenith));
                Axes frame{tangent, cross(l, tangent), l};
                for (int i = 0; i < samples; i++) {
                    result += weights[i] * surface.point(frame.world(rays[i]));
                }
            }
            return result;
        }
    };

    double estimate(V3 l, int version) const {
        if (dot(n, l) <= 0. || nv <= 0.) {
            return 0.;
        }
        V3 sum = l + v;
        if (sum.z <= .00001) {
            return 0.;
        }
        V3 p = sum / sum.z;
        V3 q = p + slope;
        if (version == 3 &&
            (sq(q.x) + sq(q.y)) * sq(sum.z) >
                54.2 * mss * sq(sum.z + radius) + 2. * sq(radius) * (1. + norm2(slope))) {
            return 0.;
        }
        V3 t = l - l.z * p;
        double source = .5 * sq(radius / sum.z);
        double xx = 1.47 * mss, yy = .53 * mss, xy = 0.;
        if (version == 0) {
            xx = yy = mss + .0000054;
        } else if (version == 1) {
            xx += .0000054;
            yy += .0000054;
        } else {
            xx += source * (1. + sq(p.x) - sq(t.x));
            yy += source * (1. + sq(p.y) - sq(t.y));
            xy = source * (p.x * p.y - t.x * t.y);
        }
        double det = xx * yy - xy * xy;
        double value = (yy * sq(q.x) + xx * sq(q.y) - 2. * xy * q.x * q.y) / det;
        double shape = std::exp(-value);
        if (version == 3 && source > .012 * mss) {
            double sx = xx - 1.47 * mss, sy = yy - .53 * mss;
            double a = (yy * q.x - xy * q.y) / det, b = (xx * q.y - xy * q.x) / det;
            double u = sx * a + xy * b, v0 = sy * b + xy * a;
            double x = 2. * (a * u + b * v0);
            double y = 2. * (yy * sq(u) + xx * sq(v0) - 2. * xy * u * v0) / det;
            double trace = (yy * sx + xx * sy - 2. * xy * xy) / det;
            double norm = trace * trace - 2. * (sx * sy - xy * xy) / det;
            double correction =
                -(x * x - 2. * trace * x - 4. * y + trace * trace + 2. * norm) / 24.;
            double detS = (sx * sy - xy * xy) / det;
            double tr3 = trace * (norm - detS), z = trace * y - detS * x;
            double k1 = x - trace, k2 = 2. * norm - 4. * y, k3 = 24. * z - 8. * tr3;
            double sixth = k1 * (k1 * k1 + 3. * k2) + k3;
            double tangent = std::max(0., x - trace - 4. * y / std::max(x, 1.e-10));
            sixth -= tangent * tangent * tangent;
            shape *= std::max(0., 1. + correction + sixth / 144.);
        }
        if (version == 3 && value > 20.) {
            shape = 0.;
        }
        double d = shape * n.z * sq(norm2(p)) / (pi * std::sqrt(det));
        double response =
            d * smith(l, true) * smith(v, true) * fresnel(.5 * length(sum)) / (4. * nv);
        if (version < 3 || mss >= .1 * sq(radius)) {
            return response;
        }
        V3 chord = specular - l;
        V3 normal = unit(chord - specular * dot(chord, specular));
        auto variance = [&](V3 dir) {
            V3 delta = 2. * n.z * (nv * dir + dot(dir, n) * (v - 2. * nv * n));
            return mss * (.735 * sq(delta.x) + .265 * sq(delta.y));
        };
        double rad = variance(normal);
        double lat = variance(cross(specular, normal));
        double w = std::sqrt(5. * rad + 2.5 * sq(lat / radius) + 1.e-18);
        double x = radius - length(chord) - .5 * lat / radius;
        double disc = smooth(.5 + .5 * x / w) * fresnel(nv) / (pi * sq(radius));
        return std::lerp(disc, response, smooth(mss / (.1 * sq(radius))));
    }
};

struct Metric {
    double expected{}, obtained{}, error{};

    void add(double w, double exact, double estimate) {
        expected += w * exact;
        obtained += w * estimate;
        error += w * std::abs(estimate - exact);
    }
};

template <int samples> void compare(std::array<Metric, 4> &metrics, const Surface &surface) {
    constexpr int n = 39;
    Surface::Quadrature<samples> oracle(surface);
    V3 r = surface.specular;
    V3 t = unit(cross(zenith, r));
    V3 b = cross(t, r);
    double range = radius + 6. * std::sqrt(surface.mss);
    double width = radius + 6. * std::sqrt(surface.mss) * surface.nv;
    for (int y = -n; y <= n; y++) {
        for (int x = -n; x <= n; x++) {
            V3 v = r + t * (width * x / n) + b * (range * y / n);
            V3 l = unit(v);
            if (l.z <= 0.) {
                continue;
            }
            double exact = oracle(l);
            double area = width * range / (norm2(v) * length(v));
            for (int k = 0; k < int(metrics.size()); k++) {
                metrics[k].add(area, exact, surface.estimate(l, k));
            }
        }
    }
}
} // namespace

int main() {
    std::printf("RMS slope | isotropic, anisotropic, covariance, finite disc | relative L1 + "
                "relative flux\n");
    for (double sigma : {0., .0002, .0005, .001, .002, .004, .01, .05, .15}) {
        std::array<Metric, 4> totals{};
        for (double elevation : {5., 15., 45., 75.}) {
            for (double angle : {0., 45., 90.}) {
                auto view = orientation(rad(angle), rad(elevation)).forward;
                Surface model{{}, view, sq(sigma)};
                if (sigma < .0015) {
                    compare<1536>(totals, model);
                } else if (sigma < .01) {
                    compare<512>(totals, model);
                } else {
                    compare<64>(totals, model);
                }
            }
        }
        std::printf("%.4f", sigma);
        for (auto m : totals) {
            std::printf(" | %7.3f%% %+7.3f%%", 100. * m.error / m.expected,
                        100. * (m.obtained / m.expected - 1.));
        }
        std::printf("\n");
        auto m = totals.back();
        if (!(m.error / m.expected < .08 && std::abs(m.obtained / m.expected - 1.) < .01)) {
            return 1;
        }
    }
}
