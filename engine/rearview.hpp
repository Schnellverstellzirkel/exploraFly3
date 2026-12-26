#pragma once
#include "framing.hpp"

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
} // namespace fly::wyvern
