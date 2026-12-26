#pragma once
#include "contact.motion.hpp"
#include "contact.wedge.hpp"

namespace fly::contact {
// Transform a terrain cell half to a canonical local wedge. The upper
// half has the same inequalities after exchanging the two horizontal axes.
struct Facet {
    V3 origin;
    Wedge wedge;
    bool upper;

    Facet(double x, double y, const Cell &cell, bool flip) : origin{x, y, cell.sw}, upper(flip) {
        double corner = flip ? cell.nw : cell.se;
        wedge = {(corner - cell.sw) / spacing, (cell.ne - corner) / spacing};
    }

    V3 orient(V3 p) const { return upper ? V3{p.y, p.x, p.z} : p; }

    V3 local(V3 p) const { return orient(p - origin); }

    Triangle local(Triangle t) const { return {local(t.a), local(t.b), local(t.c)}; }

    Witness contact(double time, V3 p) const {
        return {time, origin + orient(wedge.surface(p)), orient(unit({-wedge.gx, -wedge.gy, 1.}))};
    }
};

// A translating triangle through the rotational chord midpoints.
// The componentwise midpoint of the three velocity extrema minimizes
// the largest deviation from one common translation in each coordinate.
struct Envelope {
    Triangle triangle;
    V3 velocity;
    double error;

    Envelope(Triangle a, Triangle b, double pad) {
        V3 x = b.a - a.a, y = b.b - a.b, z = b.c - a.c;
        V3 lo{std::min({x.x, y.x, z.x}), std::min({x.y, y.y, z.y}), std::min({x.z, y.z, z.z})};
        V3 hi{std::max({x.x, y.x, z.x}), std::max({x.y, y.y, z.y}), std::max({x.z, y.z, z.z})};
        velocity = (lo + hi) * .5;
        triangle = {a.a + (x - velocity) * .5, a.b + (y - velocity) * .5,
                    a.c + (z - velocity) * .5};
        V3 spread = hi - lo;
        error = pad + .25 * std::max({spread.x, spread.y, spread.z});
    }
};

struct Cast {
    const Motion &motion;
    Triangle body;
    Facet facet;
    static constexpr double tolerance = .000025;

    Triangle at(double t) const {
        auto pose = motion.at(t);
        return facet.local({pose(motion.local(body.a, t)), pose(motion.local(body.b, t)),
                            pose(motion.local(body.c, t))});
    }

    // Subdivision tightens the rotation envelope. A pure translation
    // needs just one interval test. Rejection skips the entire interval.
    void visit(double start, double end, Triangle a, Triangle b, Witness &hit) const {
        if (start >= hit.time) {
            return;
        }
        double dt = end - start;
        auto w = facet.wedge;
        Interval range;
        if (hit.time < end) {
            range.high = (hit.time - start) / dt;
        }
        double pad = motion.pad(dt);
        // A projected support minimum is concave in the positions.
        // Its endpoint chord, less the rotation error, is a lower
        // bound. Tighten before expanding the wedge, especially for
        // near misses parallel to a face over a long arc.
        auto bound = [&](V3 n, double h) {
            double x = std::min({dot(n, a.a), dot(n, a.b), dot(n, a.c)}) - h;
            double y = std::min({dot(n, b.a), dot(n, b.b), dot(n, b.c)}) - h;
            if (x <= 0. && y <= 0.) {
                return true;
            }
            double scale = std::abs(n.x) + std::abs(n.y) + std::abs(n.z);
            double slack = scale * pad;
            if (std::min(x, y) > slack) {
                return false;
            }
            if (x > 0. && y > 0.) {
                slack = scale * cushion + motion.projectedCurvature(facet.orient(n)) * dt * dt / 8;
            }
            return range.clip(x - slack, y - x);
        };
        if (!bound({-w.gx, -w.gy, 1.}, 0.) || !bound(north - east, 0.) || !bound(east, w.size) ||
            !bound(-north, 0.)) {
            return;
        }
        Envelope path(a, b, pad);
        double e = path.error;
        double slope = 1. + std::abs(w.gx) + std::abs(w.gy);
        // Expand each half-space by the support of [-e,e]^3. Moving
        // y>=0, x>=y and x<=size out gives a new SW corner and size.
        V3 offset{-3 * e, -e, (slope - 3 * w.gx - w.gy) * e};
        Wedge expanded{w.gx, w.gy, w.size + 4 * e};
        Triangle from = path.triangle + (-offset);
        if (!range.cast(from, path.velocity, expanded)) {
            return;
        }
        double time = start + range.low * dt;
        if (time >= hit.time) {
            return;
        }
        V3 witness;
        double mid = (start + end) * .5;
        if (e * slope <= tolerance || mid == start || mid == end) {
            Triangle moved = from + path.velocity * range.low;
            if (expanded.lowest(moved, witness)) {
                hit = facet.contact(time, witness + offset);
            }
            return;
        }
        // The chord error at the isolated time can be much smaller
        // than the envelope over the full interval. Check the original
        // footprint there before requesting more rigid transforms.
        double u = range.low;
        double error = slope * (cushion + 4 * (pad - cushion) * u * (1 - u));
        if (error <= tolerance) {
            Triangle chord{a.a + (b.a - a.a) * u, a.b + (b.b - a.b) * u, a.c + (b.c - a.c) * u};
            if (w.lowest(chord, witness) && w.clearance(witness) + error <= tolerance) {
                hit = facet.contact(time, witness);
                return;
            }
        }
        if (range.high - range.low < .25) {
            // The interval test already isolated a short window.
            double lo = start + dt * std::max(0., range.low - 1.e-10);
            double hi = start + dt * std::min(1., range.high + 1.e-10);
            visit(lo, hi, lo == start ? a : at(lo), hi == end ? b : at(hi), hit);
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
} // namespace fly::contact
