#pragma once
#include "contact.arc.hpp"
#include "shoreflora_contact.hpp"

namespace fly::contact {
// Separating-axis cast of an aircraft triangle against a finite
// half-space intersection. The terrain's downward prisms would close
// holes between ledges and extend a projecting lip all the way down.
struct BlockHull {
    const shore::Solid &solid;
    V3 vertices[shore::shapeVertices];

    explicit BlockHull(const shore::Solid &s) : solid(s) {
        // Each spall vertex lies on two unbroken faces and one corner
        // cut. Use the same planes as the rendered convex shadow.
        auto face = [&](int corner, int k) {
            return s.planes[2 * k + ((corner >> k) & 1)];
        };
        for (int i = 0; i < 8; ++i) {
            for (int k = 0; k < 3; ++k) {
                auto p = face(i, (k + 1) % 3), q = face(i, (k + 2) % 3), r = s.planes[6 + i];
                auto a = p.xyz(), b = q.xyz(), c = r.xyz();
                auto t = cross(a, b);
                vertices[3 * i + k] = (cross(b, c) * p.w + cross(c, a) * q.w + t * r.w) *
                                        (s.width / dot(t, c));
            }
        }
    }

    // Clip time against face normals of both hulls, then all pairs of
    // edge directions. A single projected interval handles both signs.
    bool interval(const Envelope &path, Interval &range, double slack) const {
        Triangle t = path.triangle;
        for (int i = 0; i < shore::shapePlanes; ++i) {
            auto p = solid.planes[i];
            auto n = p.xyz();
            double d = std::min({dot(n, t.a), dot(n, t.b), dot(n, t.c)});
            if (!range.clip(d - p.w * solid.width - slack, dot(n, path.velocity))) {
                return false;
            }
        }
        auto overlap = [&](V3 n) {
            double error = length(n) * slack;
            double lo = dot(n, vertices[0]), hi = lo;
            for (int i = 1; i < shore::shapeVertices; ++i) {
                double d = dot(n, vertices[i]);
                lo = std::min(d, lo);
                hi = std::max(d, hi);
            }
            double a = dot(n, t.a), b = dot(n, t.b), c = dot(n, t.c);
            double v = dot(n, path.velocity);
            return range.clip(std::min({a, b, c}) - hi - error, v) &&
                   range.clip(lo - std::max({a, b, c}) - error, -v);
        };
        if (!overlap(cross(t.b - t.a, t.c - t.a))) {
            return false;
        }
        for (auto d : {t.b - t.a, t.c - t.b, t.a - t.c}) {
            for (int i = 0; i < 8; ++i) {
                for (int k = 0; k < 3; ++k) {
                    V3 v = vertices[3 * i + k];
                    if (!overlap(cross(d, vertices[3 * i + (k + 1) % 3] - v))) {
                        return false;
                    }
                    if (!(i & (1 << k)) &&
                        !overlap(cross(d, vertices[3 * (i | (1 << k)) + k] - v))) {
                        return false;
                    }
                }
            }
        }
        return true;
    }

    // A clipped triangle gains at most one vertex per convex cut.
    // Recover a point and outward normal even for an initial overlap.
    void witness(Triangle t, double time, double slack, Witness &hit) const {
        constexpr int size = 3 + shore::shapePlanes;
        V3 a[size]{t.a, t.b, t.c}, b[size];
        int count = 3;
        V3 *from = a, *to = b;
        for (int i = 0; i < shore::shapePlanes; ++i) {
            V3 p = from[count - 1];
            double d = solid.side(i, p) - slack;
            int n = 0;
            for (int j = 0; j < count; ++j) {
                auto q = from[j];
                double f = solid.side(i, q) - slack;
                if ((d > 0.) != (f > 0.)) {
                    to[n++] = p + (q - p) * (d / (d - f));
                }
                if (f <= 0.) {
                    to[n++] = q;
                }
                p = q;
                d = f;
            }
            if (!n) {
                return;
            }
            std::swap(from, to);
            count = n;
        }
        double best = -1.e6;
        int closest = 0;
        for (int i = 0; i < shore::shapePlanes; ++i) {
            double d = solid.side(i, from[0]);
            if (d > best) {
                best = d;
                closest = i;
            }
        }
        V3 n = unit(solid.planes[closest].xyz());
        hit = {time, solid.centre + solid.axes.world(from[0] - n * best), solid.axes.world(n)};
    }
};

struct BlockCast {
    const Motion &motion;
    const BlockHull &hull;
    Triangle body;

    Triangle at(double t) const {
        auto pose = motion.at(t);
        auto point = [&](V3 p) { return hull.solid.local(pose(motion.local(p, t))); };
        return {point(body.a), point(body.b), point(body.c)};
    }

    void visit(double start, double end, Triangle a, Triangle b, Witness &hit) const {
        if (start >= hit.time) {
            return;
        }
        double dt = end - start;
        Envelope path(a, b, motion.pad(dt));
        Interval range{0., std::min(1., (hit.time - start) / dt)};
        // The chord tube is per-coordinate. Add a conservative support
        // for the packed 16-bit mesh and the float plane coefficients.
        double slack = 1.733 * path.error + .000035 * hull.solid.width;
        if (!hull.interval(path, range, slack)) {
            return;
        }
        double time = start + range.low * dt;
        if (time >= hit.time) {
            return;
        }
        double mid = .5 * (start + end);
        if (path.error <= Cast::tolerance || mid == start || mid == end) {
            hull.witness(path.triangle + path.velocity * range.low, time, slack + cushion, hit);
            return;
        }
        auto centre = at(mid);
        if (range.low <= .5) {
            visit(start, mid, a, centre, hit);
        }
        if (range.high >= .5 && hit.time > mid) {
            visit(mid, end, centre, b, hit);
        }
    }
};

inline void shoreSweep(const shore::Chart &chart, Bounds span, const Body &body,
                       const Segment &segment, Witness &hit) {
    shore::nearby(chart, span, [&](const shore::Block &block, const shore::Solid &solid) {
        if (hit.time <= segment.start) {
            return;
        }
        const auto &h = shell();
        std::optional<BlockHull> hull;
        double radius = .76 * block.diameter();
        for (int i = 0; i < h.pieceCount && hit.time > segment.start; ++i) {
            const Piece &piece = h.pieces[i];
            Motion m(body, piece);
            auto s = m.segment(segment);
            auto box = m.sweep(s);
            auto lo = box.low - solid.centre, hi = solid.centre - box.high;
            if (std::max({lo.x, lo.y, lo.z, hi.x, hi.y, hi.z}) > radius) {
                continue;
            }
            if (!hull) {
                hull.emplace(solid);
            }
            auto points = h.vertices.data() + piece.vertexStart;
            V3 a[Hull::pieceLimit], b[Hull::pieceLimit];
            unsigned outside[Hull::pieceLimit], common = ~0u;
            double pad = m.pad(s.duration()) + .000035 * block.diameter();
            for (int j = 0; j < piece.count; ++j) {
                auto p = points[j].position();
                a[j] = solid.local(s.a(m.local(p, s.start)));
                b[j] = solid.local(s.b(m.local(p, s.end)));
                unsigned mask = 0;
                for (int k = 0; k < shore::shapePlanes; ++k) {
                    if (solid.side(k, a[j]) > pad && solid.side(k, b[j]) > pad) {
                        mask |= 1u << k;
                    }
                }
                outside[j] = mask;
                common &= mask;
            }
            if (common) {
                continue;
            }
            for (int j = 0; j < piece.faces && hit.time > segment.start; ++j) {
                auto f = h.faces[piece.faceStart + j];
                if (outside[f.a] & outside[f.b] & outside[f.c]) {
                    continue;
                }
                BlockCast cast{m, *hull, {points[f.a].position(), points[f.b].position(),
                                          points[f.c].position()}};
                cast.visit(s.start, s.end, {a[f.a], a[f.b], a[f.c]}, {b[f.a], b[f.b], b[f.c]},
                           hit);
            }
        }
    });
}
} // namespace fly::contact
