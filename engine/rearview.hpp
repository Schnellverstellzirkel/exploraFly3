#pragma once
#include "framing.hpp"
#include "sweep.hpp"

namespace fly::wyvern {
struct RearRay {
    V3 origin, direction;
};

// The mirror is spherical. It has a bundle of reflected rays and no
// single exact optical centre. Use the best centre for the near scene,
// and the true surface normal for the distant environment.
struct RearCamera {
    V3 centre;
    Axes axes;
    double width{}, height{};

    static constexpr double halfLensWidth = .062, halfLensHeight = .022;

    static RearRay lensPoint(double u, double v) {
        V3 n = mirrorNormal();
        V3 right = unit(cross(zenith, n)), up = cross(n, right);
        double x = u * halfLensWidth, z = v * halfLensHeight;
        double y = std::sqrt(mirrorRadius * mirrorRadius - x * x - z * z);
        V3 normal = (right * x + up * z + n * y) / mirrorRadius;
        V3 point = mirrorCentre + (normal - n) * mirrorRadius;
        return {point, normal};
    }

    static RearRay ray(V3 observer, double u, double v) {
        auto [p, n] = lensPoint(u, v);
        V3 incident = unit(p - observer);
        return {p, incident - n * (2. * dot(incident, n))};
    }

    static RearCamera fit(V3 observer) {
        // Minimize the sum of squared distances to each reflected ray.
        // Each contribution is the rank-two projector I - d d^T.
        static const auto samples = [] {
            std::array<RearRay, 49> grid;
            grid[0] = lensPoint(0., 0.);
            for (size_t i = 0; i < 48; ++i) {
                double angle = 2. * pi * double(i) / (i < 32 ? 32. : 16.);
                double x = std::cos(angle), z = std::sin(angle);
                double r = (i < 32 ? 1. : .5) / std::sqrt(std::sqrt(x * x * x * x + z * z * z * z));
                grid[i + 1] = lensPoint(x * r, z * r);
            }
            return grid;
        }();
        V3 a, b, c, t, forward;
        std::array<V3, samples.size()> directions;
        for (size_t i = 0; i < samples.size(); ++i) {
            auto [p, n] = samples[i];
            V3 incident = unit(p - observer);
            V3 d = incident - n * (2. * dot(incident, n));
            a += east - d * d.x;
            b += north - d * d.y;
            c += zenith - d * d.z;
            t += p - d * dot(d, p);
            forward += d;
            directions[i] = d;
        }
        V3 u = cross(b, c), v = cross(c, a), w = cross(a, b);
        V3 centre = V3{dot(t, u), dot(t, v), dot(t, w)} / dot(a, u);
        forward = unit(forward);
        V3 right = unit(cross(forward, zenith), east);
        V3 up = cross(right, forward);
        double width = 0., height = 0.;
        for (V3 d : directions) {
            double z = dot(d, forward);
            width = std::max(width, std::abs(dot(d, right)) / z);
            height = std::max(height, std::abs(dot(d, up)) / z);
        }
        return {centre, {right, forward, up}, width * 1.025, height * 1.035};
    }

    V3 project(V3 d) const {
        V3 q = axes.local(d);
        return {q.x / (q.y * width), -q.z / (q.y * height), q.y};
    }
};

// A sphere around the head pivot contains the eyewear camera at
// every pan and tilt. Each point of the curved lens reflects this
// sphere into a cone. Bound their union once at aircraft creation.
struct RearCone {
    static constexpr V3 pivot = eye + V3{0., -.070, 0.};
    static constexpr double headRadius = .120;
    static constexpr double lensRadius = .067;
    std::array<V3, 8> planes;

    static bool covers(V3 observer) { return norm2(observer - pivot) <= headRadius * headRadius; }

    RearCone() {
        std::array<double, 8> slopes{};
        for (size_t i = 0; i < planes.size(); ++i) {
            double a = 2 * pi * double(i) / planes.size();
            planes[i] = {std::cos(a), 0., std::sin(a)};
        }
        constexpr int nx = 32, nz = 12;
        // Maximum chord from any lens point to its nearest sample.
        // Bound the lift from planar coordinates by the sphere slope.
        double delta = std::hypot(RearCamera::halfLensWidth / nx, RearCamera::halfLensHeight / nz) /
                       std::sqrt(1. - lensRadius * lensRadius / (mirrorRadius * mirrorRadius));
        for (int i = 0; i <= nx; i++) {
            for (int j = 0; j <= nz; j++) {
                auto [p, d] = RearCamera::ray(pivot, 2. * i / nx - 1., 2. * j / nz - 1.);
                double theta = std::asin((headRadius + delta) / fly::length(p - pivot)) +
                               4. * std::asin(delta / (2. * mirrorRadius));
                double s = std::sin(theta), t = -d.y;
                // For a plane with normal (cos a,k,sin a), all reflected
                // directions obey n.d <= 0 when k*t-b >= s*sqrt(1+k²).
                for (size_t k = 0; k < planes.size(); k++) {
                    double b = dot(planes[k], d);
                    slopes[k] = std::max(slopes[k], (t * b + s * std::sqrt(t * t + b * b - s * s)) /
                                                        (t * t - s * s));
                }
            }
        }
        for (size_t i = 0; i < planes.size(); i++) {
            planes[i] = unit(planes[i] + north * slopes[i]);
        }
    }

    uint8_t outside(V3 point, double excursion = 0.) const {
        V3 p = point - mirrorCentre;
        uint8_t mask = 0;
        for (size_t k = 0; k < planes.size(); k++) {
            mask |= unsigned(dot(planes[k], p) > lensRadius + excursion) << k;
        }
        return mask;
    }

    std::vector<uint16_t> select(const Model &mesh) const {
        // The hull is authored before the blades and pilot, letting
        // these indices use sixteen bits. Fall back to the full mesh
        // if a future hull grows beyond that range.
        std::vector<uint8_t> masks(std::min<size_t>(mesh.vertices.size(), 65536));
        for (size_t k = 0; k < masks.size(); ++k) {
            const auto &v = mesh.vertices[k];
            // Articulated parts are always retained. The swept skin
            // lies within one arc length of its rest position.
            if (int(v.param.z) == 0) {
                V3 p = v.point.xyz();
                double a = std::abs(sweptAngle(p, 1.));
                masks[k] = outside(p, a > 0. ? a * fly::length(sweepArm(p)) : 0.);
            }
        }
        std::vector<uint16_t> indices;
        indices.reserve(mesh.beginRotors / 2);
        for (uint32_t i = 0; i < mesh.beginRotors; i += 3) {
            auto a = mesh.indices[i], b = mesh.indices[i + 1], c = mesh.indices[i + 2];
            if ((a | b | c) > UINT16_MAX) {
                return {};
            }
            if (!(masks[a] & masks[b] & masks[c])) {
                indices.push_back(a);
                indices.push_back(b);
                indices.push_back(c);
            }
        }
        return indices;
    }
};

// Matches the std140 block in rearview.glsl. Local metre coordinates
// keep the solver independent of the distance flown through the world.
struct RearState {
    F4 centre, side, ahead, up, clip, sphere, eye;

    static RearState camera(V3 observer, double sx = 1., double sy = 1.) {
        return encode(observer, RearCamera::fit(observer), sx, sy);
    }

    static RearState encode(V3 observer, const RearCamera &view, double sx, double sy) {
        V3 n = mirrorNormal();
        if (dot(n, observer - mirrorCentre) <= .08) {
            return {};
        }
        return {pack(view.centre, 1.),
                pack(view.axes.right / view.width, sx),
                pack(view.axes.forward, 0.),
                pack(view.axes.up / view.height, sy),
                pack(n, -dot(n, mirrorCentre) - .003),
                pack(mirrorCentre - n * mirrorRadius, mirrorRadius),
                pack(observer, RearCone::covers(observer))};
    }
};

static_assert(sizeof(RearState) == 112);
} // namespace fly::wyvern
