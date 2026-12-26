#pragma once
#include "contact.motion.hpp"

namespace fly::contact {
namespace plane {
// Plane tests use the altitude component only. Even at the highest
// terrain code a double ULP there is under half a picometre.
constexpr double bias = 4.e-12;
constexpr double tolerance = 2.e-8;

// Distance from one vertex to a horizontal plane during a rigid arc.
// Interpolating the endpoint clearances and subtracting the quadratic
// remainder bound produces a lower parabola in normalized time u.
struct Arc {
    const Motion &motion;
    V3 p;
    double height, curvature;

    double first(double start, double end, double a, double b, double limit) const {
        if (a <= 0.) {
            return start;
        }
        double dt = end - start, k = .5 * curvature * dt * dt;
        if (std::min(a, b) > .25 * k) {
            return 2.;
        }
        // Stable smaller root of a - w u + k u².
        double w = a - b + k;
        if (w <= 0. || (b > 0. && w >= 2 * k)) {
            return 2.;
        }
        double det = w * w - 4 * k * a;
        if (det < 0.) {
            return 2.;
        }
        double u = std::min(1., (2 * a) / (w + std::sqrt(det)));
        double t = start + u * dt;
        if (t >= limit) {
            return 2.;
        }
        if (2 * k * u * (1 - u) <= tolerance) {
            return t;
        }
        // Test the earlier half before the later one. Only the curved
        // intervals still capable of contact require a new transform.
        double mid = (start + end) * .5;
        double d = motion.at(mid)(motion.local(p, mid)).z - height - bias;
        double left = first(start, mid, a, d, limit);
        if (left <= 1. || mid >= limit) {
            return left;
        }
        return first(mid, end, d, b, limit);
    }
};

// The projection of a triangle onto the vertical axis attains its
// minimum at a vertex. Shared vertices are tested once per component.
inline void sweep(const Motion &m, const Segment &s, const Vertex *vertices, double height,
                  Witness &hit) {
    double a = s.a.origin.z - height - bias, b = s.b.origin.z - height - bias;
    V3 u = s.a.axes.local(zenith), v = s.b.axes.local(zenith);
    double curvature = m.projectedCurvature(zenith);
    double pad = curvature * s.duration() * s.duration() / 8.;
    double best = hit.time;
    V3 vertex{};
    for (int i = 0; i < m.piece.count; ++i) {
        V3 p = vertices[i].position();
        double begin = a + dot(u, m.local(p, s.start));
        if (begin <= 0.) {
            best = s.start;
            vertex = p;
            break;
        }
        double end = b + dot(v, m.local(p, s.end));
        if (std::min(begin, end) > pad) {
            continue;
        }
        double impact = Arc{m, p, height, curvature}.first(s.start, s.end, begin, end, best);
        if (impact < best) {
            best = impact;
            vertex = p;
        }
    }
    if (best < hit.time) {
        V3 point = (best == s.start ? s.a : m.at(best))(m.local(vertex, best));
        point.z = height;
        hit = {best, point, zenith};
    }
}
} // namespace plane
} // namespace fly::contact
