#pragma once
#include "contact.bounds.hpp"
#include "contact.hull.hpp"

namespace fly::contact {
struct Witness {
    double time = 2.;
    V3 point{}, normal = zenith;
};

struct Pose {
    V3 origin;
    Axes axes;

    V3 operator()(V3 p) const { return origin + axes.world(p); }

    Pose hinge(const Hinge &joint, double angle) const {
        if (angle == 0.) {
            return *this;
        }
        Rotation q = spin(joint.axis * angle);
        return {(*this)(joint.pivot - q * joint.pivot),
                {axes.world(q * east), axes.world(q * north), axes.world(q * zenith)}};
    }

    Bounds box(V3 centre, V3 extent) const {
        auto absolute = [](V3 p) { return V3{std::abs(p.x), std::abs(p.y), std::abs(p.z)}; };
        V3 c = (*this)(centre);
        V3 e = absolute(axes.right) * extent.x + absolute(axes.forward) * extent.y +
               absolute(axes.up) * extent.z;
        return {c - e, c + e};
    }
};

struct Segment {
    double start, end;
    Pose a, b;

    double duration() const { return end - start; }

    Bounds sweep(V3 centre, V3 extent, double pad) const {
        auto x = a.box(centre, extent), y = b.box(centre, extent);
        return {{std::min(x.low.x, y.low.x) - pad, std::min(x.low.y, y.low.y) - pad,
                 std::min(x.low.z, y.low.z) - pad},
                {std::max(x.high.x, y.high.x) + pad, std::max(x.high.y, y.high.y) + pad,
                 std::max(x.high.z, y.high.z) + pad}};
    }
};

// Constant centre velocity and shortest body rotation over one tick.
// Hinge angles interpolate in joint space over the same time interval.
struct Body {
    const Airframe &a, &b;
    V3 origin, travel, turn;
    double angle;

    Body(const Airframe &from, const Airframe &to, V3 local)
        : a(from), b(to), origin(local), travel(b.location - a.location),
          turn((a.pose.inverse() * b.pose).vector()), angle(length(turn)) {}

    Pose at(double t) const { return {origin + travel * t, (a.pose * spin(turn * t)).axes()}; }

    Segment segment(double start, double end) const {
        return {start, end, start == 0. ? Pose{origin, a.pose.axes()} : at(start),
                end == 1. ? Pose{origin + travel, b.pose.axes()} : at(end)};
    }

    Bounds sweep(const Hull &h, const Segment &s) const {
        double arc = angle * s.duration();
        return s.sweep(h.centre, h.extent, Hull::radius * arc * arc / 8 + cushion);
    }
};

struct Motion {
    const Body &body;
    const Piece &piece;
    Hinge hinge;
    double initial{}, change{}, angularTravel{}, curvature{};

    Motion(const Body &b, const Piece &p) : body(b), piece(p), hinge(p.joint) {
        if (p.joint) {
            initial = hinge.angle(b.a.actuators);
            change = hinge.angle(b.b.actuators) - initial;
        }
        // Twice differentiate Q(t)(pivot+H(t)q). The mixed term
        // accounts for simultaneous aircraft and control rotation.
        double h = std::abs(change) * p.reach;
        angularTravel = p.radius * b.angle + h;
        curvature = p.radius * b.angle * b.angle + h * (2 * b.angle + std::abs(change));
    }

    // For a tangent-free chord interpolation with |p''| <= M,
    // error at parameter u <= M duration² u (1-u) / 2.
    double pad(double duration) const { return curvature * duration * duration / 8 + cushion; }

    // Rotation about a face normal does not change distance to its
    // plane. Retain the component perpendicular to that normal.
    double projectedCurvature(V3 n) const {
        double turn = length(cross(n, body.a.pose * body.turn));
        double hingeRate = std::abs(change);
        return (piece.radius * body.angle + 2 * piece.reach * hingeRate) * turn +
               piece.reach * hingeRate * hingeRate * length(n);
    }

    Pose at(double t) const { return body.at(t).hinge(hinge, initial + change * t); }

    Segment segment(const Segment &s) const {
        return {s.start, s.end, s.a.hinge(hinge, initial + change * s.start),
                s.b.hinge(hinge, initial + change * s.end)};
    }

    Bounds sweep(const Segment &s) const {
        return s.sweep(piece.centre, piece.extent, pad(s.duration()));
    }
};
} // namespace fly::contact
