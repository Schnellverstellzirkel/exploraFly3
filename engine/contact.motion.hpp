#pragma once
#include "contact.bounds.hpp"
#include "contact.hull.hpp"
#include "sweep.hpp"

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

    Pose sweep(double x, double boost) const {
        V3 pivot{std::copysign(wyvern::sweepPivotX, x), wyvern::sweepPivotY, 0.};
        double theta = -std::copysign(rad(wyvern::sweepDegrees) * boost, x);
        double c = std::cos(theta), s = std::sin(theta);
        Axes rotated{axes.right * c + axes.forward * s, axes.forward * c - axes.right * s, axes.up};
        return {(*this)(pivot)-rotated.world(pivot), rotated};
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
    double initial{}, change{}, turnTerm{}, localAcceleration{}, curvature{}, maximumBoost{};

    Motion(const Body &b, const Piece &p) : body(b), piece(p), hinge(p.joint) {
        if (p.joint) {
            initial = hinge.angle(b.a.actuators);
            change = hinge.angle(b.b.actuators) - initial;
        }
        // Differentiate the nested body, sweep and control rotations.
        double speed = std::abs(change) * p.reach;
        localAcceleration = speed * std::abs(change);
        if (p.sweepRadius != 0.) {
            maximumBoost = std::max(b.a.boost, b.b.boost);
            if (maximumBoost > 0.) {
                double rate = std::abs(b.b.boost - b.a.boost);
                double accel = 0.;
                if (p.blend && change != 0.) {
                    // The blend is a cubic smoothstep of the deflected
                    // span coordinate. Its first two derivative bounds
                    // on [0,1] are 1.5 and 6.
                    constexpr double span = wyvern::sweepEnd - wyvern::sweepStart;
                    double dx = speed * length(cross(hinge.axis, east)) / span;
                    double dw = 1.5 * dx;
                    double ddw = 6. * dx * dx + dw * std::abs(change);
                    accel = 2. * rate * dw + maximumBoost * ddw;
                    rate += maximumBoost * dw;
                }
                constexpr double turn = rad(wyvern::sweepDegrees);
                rate *= turn;
                localAcceleration +=
                    2. * rate * speed + p.sweepRadius * (rate * rate + turn * accel);
                speed += p.sweepRadius * rate;
            }
        }
        turnTerm = p.radius * b.angle + 2. * speed;
        curvature = turnTerm * b.angle + localAcceleration;
    }

    // For a tangent-free chord interpolation with |p''| <= M,
    // error at parameter u <= M duration² u (1-u) / 2.
    double pad(double duration) const { return curvature * duration * duration / 8 + cushion; }

    // Rotation about a face normal does not change distance to its
    // plane. Retain the component perpendicular to that normal.
    double projectedCurvature(V3 n) const {
        double turn = length(cross(n, body.a.pose * body.turn));
        return turnTerm * turn + localAcceleration * length(n);
    }

    double boost(double t) const { return std::lerp(body.a.boost, body.b.boost, t); }

    bool deforms() const { return maximumBoost > 0. && piece.blend; }

    // One rigid matrix handles the complete outboard panel, pitot
    // and aileron. Only the transition strip needs per-vertex sweep.
    Pose transform(Pose frame, double t) const {
        if (maximumBoost > 0.) {
            if (piece.blend) {
                return frame;
            }
            frame = frame.sweep(piece.centre.x, boost(t));
        }
        return frame.hinge(hinge, initial + change * t);
    }

    V3 local(V3 p, double t) const {
        if (deforms()) {
            p = hinge.apply(p, initial + change * t);
            return wyvern::sweptPoint(p, boost(t), piece.joint);
        }
        return p;
    }

    Pose at(double t) const { return transform(body.at(t), t); }

    Segment segment(const Segment &s) const {
        return {s.start, s.end, transform(s.a, s.start), transform(s.b, s.end)};
    }

    Bounds sweep(const Segment &s) const {
        double allowance = pad(s.duration());
        if (deforms()) {
            Segment nominal{s.start, s.end, s.a.hinge(hinge, initial + change * s.start),
                            s.b.hinge(hinge, initial + change * s.end)};
            allowance += maximumBoost * rad(wyvern::sweepDegrees) * piece.sweepRadius;
            return nominal.sweep(piece.centre, piece.extent, allowance);
        }
        return s.sweep(piece.centre, piece.extent, allowance);
    }
};
} // namespace fly::contact
