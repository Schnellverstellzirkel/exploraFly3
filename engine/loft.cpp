#include "loft.hpp"

namespace fly::wyvern {
namespace {
Axes around(V3 axis) {
    V3 f = unit(axis);
    V3 r = unit(cross(f, std::abs(f.z) < .92 ? zenith : north), east);
    return {r, f, cross(r, f)};
}
} // namespace

void Builder::grid(uint32_t base, int nu, int nv, bool reverse) {
    for (int j = 0; j < nv; j++) {
        for (int i = 0; i < nu; i++) {
            uint32_t a = base + j * (nu + 1) + i, b = a + 1, c = a + nu + 1, d = c + 1;
            if (reverse) {
                std::swap(b, c);
            }
            for (auto idx : {a, b, d, a, d, c}) {
                indices.push_back(idx);
            }
        }
    }
}

void Builder::sweep(Finish m, std::span<const V3> path, V3 reference, double radius, double depth,
                    int sides, bool square) {
    if (path.size() < 2) {
        return;
    }
    uint32_t base = vertices.size();
    V3 tangent = unit(path[1] - path[0]);
    V3 right = unit(cross(tangent, reference), around(tangent).right);
    auto reflect = [](V3 v, V3 n) { return v - n * (2 * dot(v, n) / std::max(norm2(n), 1.e-24)); };
    double station = 0;
    for (size_t j = 0; j < path.size(); ++j) {
        if (j > 0) {
            // Wang et al. double reflection through the chord and tangent
            // bisectors. Transport a single profile through all bends.
            V3 chord = path[j] - path[j - 1];
            station += fly::length(chord);
            V3 next = j + 1 == path.size() ? unit(chord)
                                           : unit(unit(chord) + unit(path[j + 1] - path[j]));
            right = unit(reflect(reflect(right, chord), next - reflect(tangent, chord)), right);
            tangent = next;
        }
        V3 up = cross(right, tangent);
        for (int i = 0; i <= sides; ++i) {
            double u = double(i) / sides;
            double x = std::sin(u * 2 * pi), y = std::cos(u * 2 * pi);
            double scale = square ? 1. / std::sqrt(std::sqrt(x * x * x * x + y * y * y * y)) : 1.;
            V3 point = path[j] + (right * (x * radius) + up * (y * depth)) * scale;
            V3 normal = unit(right * ((square ? x * x * x : x) / radius) +
                             up * ((square ? y * y * y : y) / depth));
            vertices.push_back({pack(point, m),
                                pack(normal, occlusion),
                                {float(u), float(station), part, detail}});
        }
    }
    grid(base, sides, int(path.size() - 1));
}

void Builder::ellipsoid(Finish m, V3 centre, V3 radii, int sides, int segments) {
    patch(
        m, sides, segments,
        [&](double u, double v) {
            double t = u * 2 * pi, p = pi * (v - .5);
            return centre + hadamard(radii, {std::sin(t) * std::cos(p), std::sin(p),
                                             std::cos(t) * std::cos(p)});
        },
        false, true);
}

void Builder::rod(Finish m, V3 a, V3 b, double radius, double endRadius, int sides) {
    Axes basis = around(b - a);
    if (endRadius < 0) {
        endRadius = radius;
    }
    patch(
        m, sides, 1,
        [&](double u, double v) {
            double t = u * 2 * pi;
            return a + (b - a) * v +
                   (basis.right * std::sin(t) + basis.up * std::cos(t)) *
                       std::lerp(radius, endRadius, v);
        },
        false, true);
}

void Builder::box(Finish m, V3 centre, V3 radius, Axes axes) {
    for (V3 d : {east, north, zenith}) {
        V3 a{d.z, d.x, d.y}, b = cross(d, a);
        for (double s : {-1., 1.}) {
            patch(
                m, 1, 1,
                [&](double u, double v) {
                    return centre +
                           axes.world(hadamard(radius, d * s + a * (2 * u - 1) + b * (2 * v - 1)));
                },
                s < 0);
        }
    }
}

void Builder::tube(Finish m, V3 centre, V3 axis, double radius, double innerRadius, int sides) {
    Axes basis = around(axis);
    patch(
        m, sides, 9,
        [&](double u, double v) {
            double t = u * 2 * pi, p = 2 * pi * v;
            return centre +
                   (basis.right * std::sin(t) + basis.up * std::cos(t)) *
                       (radius + innerRadius * std::cos(p)) +
                   basis.forward * (innerRadius * std::sin(p));
        },
        false, true);
}
} // namespace fly::wyvern
