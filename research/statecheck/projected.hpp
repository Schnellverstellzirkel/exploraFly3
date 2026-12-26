#pragma once
#include "lakes.hpp"
#include <array>
#include <optional>

namespace statecheck {
using namespace fly;

struct Candidates {
    double best = .033, other = 0., level = 0.;

    void consider(double z, double score) {
        if (score > best) {
            if (z != level) {
                other = best;
            }
            best = score;
            level = z;
        } else if (z != level) {
            other = std::max(other, score);
        }
    }

    Plane plane() const {
        double t = std::clamp(2 * (best - other) / best, 0., 1.);
        return {level, t * t * (3. - 2. * t)};
    }
};

// A small camera quadrature rule. Each ray stores horizontal travel per
// metre of descent and the coefficient of curvature at its plane crossing.
template <int N> struct Downward {
    struct Ray {
        double x, y, q;
    };

    std::array<Ray, N * N> rays;
    int count{};

    explicit Downward(const Camera &c, double aspect) {
        const double half = std::tan(.5 * c.verticalFov);
        V3 x = c.axes.right * (half * aspect), y = c.axes.up * half;
        for (int j = 0; j < N; ++j) {
            V3 row = c.axes.forward + y * ((2. * j + 1.) / N - 1.);
            for (int i = 0; i < N; ++i) {
                V3 v = row + x * ((2. * i + 1.) / N - 1.);
                if (v.z >= -1.e-6) {
                    continue;
                }
                double u = -v.x / v.z, w = -v.y / v.z;
                rays[count++] = {u, w, 2. * (u * u + w * w) / 6371000.};
            }
        }
    }

    // One score unit corresponds to one screen sample. Historical angular
    // estimate supplies a fractional prior only for undersampled planes.
    double weight(const Terrain &field, const Camera &c, const Lake *lake) const {
        const double z = lake ? lake->centre.z : 0.;
        const double h = c.eye.z - z;
        double sum = 0.;
        for (int i = 0; i < count; ++i) {
            auto r = rays[i];
            double d = 1. - r.q * h;
            if (d <= 0) {
                continue;
            }
            double scale = 2 * h / (1 + std::sqrt(d));
            double x = c.eye.x + r.x * scale, y = c.eye.y + r.y * scale;
            if (lake && (std::abs(x - lake->centre.x) > lake->half.x ||
                         std::abs(y - lake->centre.y) > lake->half.y)) {
                continue;
            }
            double elevation = field.elevation(x, y);
            double diff = lake ? std::abs(elevation - z) : elevation;
            if (diff >= .75) {
                continue;
            }
            // A single interior obstruction removes many far ocean hits through
            // ridges while keeping cost proportional to visible body candidates.
            double block = field.elevation(.5 * (x + c.eye.x), .5 * (y + c.eye.y)) -
                           (c.eye.z - .5 * scale + .25 * (scale - h));
            double visible = std::clamp(1. - block / std::max(gridStep, .0625 * h), 0., 1.);
            sum += visible * std::clamp((.75 - diff) / .5625, 0., 1.);
        }
        return sum;
    }
};

template <int N = 3>
inline Plane projectedPlane(const Terrain &field, std::span<const Lake> lakes, const Camera &camera,
                            double aspect) {
    Candidates ranking{};
    std::optional<Downward<N>> visible;
    for (const auto &lake : lakes) {
        const V3 d = lake.centre - camera.eye;
        if (d.z >= 0) {
            continue;
        }
        V3 offset{std::max(0., std::abs(d.x) - lake.half.x),
                  std::max(0., std::abs(d.y) - lake.half.y), d.z};
        double area = gridStep * gridStep * lake.cells;
        double distance2 = norm2(offset);
        if (distance2 > area * 80.) {
            continue;
        }
        if (!visible) {
            visible.emplace(camera, aspect);
            ranking.best += visible->weight(field, camera, nullptr);
        }
        double radius = std::sqrt(area);
        double front = dot(d, camera.axes.forward);
        double orient = std::clamp(.65 + front / std::max(20., radius), 0., 1.);
        double foreshortening = std::min(1., (-d.z + .15 * radius) / std::sqrt(distance2));
        double score = orient * foreshortening * area / (distance2 + .18 * norm2(d) + 25.);
        ranking.consider(lake.centre.z,
                         score / (1. + score) + visible->weight(field, camera, &lake));
    }
    return ranking.plane();
}
} // namespace statecheck
