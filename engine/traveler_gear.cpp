#include "traveler_gear.hpp"
#include "traveler_wing.hpp"
#include "wing.hpp"

namespace fly::traveler {
namespace {
using Surface = Gear::Surface;

double gap(Surface site, Point p) {
    return p.z - site(p.x, p.y);
}

V3 normal(Surface site, Point p, double ground) {
    // Estimate a tyre-sized support plane. At a deck edge use the slope
    // on the supporting side, never a ramp from the river bed to the slab.
    constexpr double h = .12;
    auto slope = [ground](double a, double b) {
        double left = ground - a, right = b - ground;
        if (std::abs(left - right) > h || !std::isfinite(left + right)) {
            double near = std::abs(left) < std::abs(right) ? left : right;
            return std::isfinite(near) ? near / h : 0.;
        }
        return (left + right) / (2. * h);
    };
    double x = slope(site(p.x - h, p.y), site(p.x + h, p.y));
    double y = slope(site(p.x, p.y - h), site(p.x, p.y + h));
    return unit({-x, -y, 1.});
}

bool strike(Surface site, const Body &b) {
    // The entire disk sweeps during a few ticks. Its lowest point lies
    // in the plane normal to the shaft, regardless of the current phase.
    V3 f = b.axes.forward;
    V3 low = unit(f * f.z - zenith, -b.axes.up);
    if (gap(site, b.at(north * ahead) + low * shaft::radius) <= 0.) {
        return true;
    }
    constexpr double tip = Traveler::span * .5;
    constexpr V3 hull[] = {{-tip, -.95, -.27}, {tip, -.95, -.27}, {-tip, .04, -.26},
                           {tip, .04, -.26},   {0., -4.1, -.19}, {0., -4.15, 1.22},
                           {0., 0., -.65},     {0., 0., .67}};
    for (auto point : hull) {
        if (gap(site, b.at(point)) <= 0.) {
            return true;
        }
    }
    return false;
}

struct Motion {
    V3 linear, angular;
    V3 at(V3 r) const { return linear + cross(angular, r); }
};

// A unit impulse in this direction changes the speed at the same
// contact by 'inverse'. All wheel constraints share one rigid body.
struct Axis {
    V3 linear{}, angular{};
    double inverse{}, impulse{};

    Axis() = default;
    Axis(V3 direction, V3 r, double inverseMass, V3 inverseInertia) {
        linear = direction;
        V3 torque = cross(r, direction);
        angular = hadamard(inverseInertia, torque);
        inverse = inverseMass + dot(angular, torque);
    }

    void apply(Motion &m, double inverseMass, double next) {
        double delta = next - impulse;
        m.linear += linear * (inverseMass * delta);
        m.angular += angular * delta;
        impulse = next;
    }
};

struct Contact {
    V3 arm;
    Axis up, along, side;
    double depth{}, speed{}, rim{}, wheelMass{}, brake{}, spring{}, damping{};

    double resistance() const { return brake + .018 * up.impulse; }

    void solve(Motion &m, double inverseMass) {
        // Unilateral, implicit spring-damper. The depth at the free end
        // of the tick is corrected by half a tick of contact delta-v.
        double vn = dot(m.at(arm), up.linear);
        double correction = (spring - up.impulse - damping * vn) / (1. + damping * up.inverse);
        up.apply(m, inverseMass, std::max(0., up.impulse + correction));

        double longitudinal = 0., lateral = 0.;
        if (up.impulse > 0.) {
            V3 v = m.at(arm);
            double forward = dot(v, along.linear) - along.impulse * along.inverse;
            double right = dot(v, side.linear) - side.impulse * side.inverse;
            // Slip stiffness per unit normal load. At walking pace the
            // compliance tends to zero, permitting true static friction.
            double slip = speed / up.impulse;
            double k = along.inverse + slip / 12.;
            lateral = -right / (side.inverse + slip / 8.);

            // Eliminate wheel spin and the brake constraint together.
            // If the brake can absorb all remaining angular momentum,
            // solve for a locked wheel. Otherwise let the wheel rotate.
            longitudinal = -forward / k;
            double stop = wheelMass * rim - longitudinal;
            if (std::abs(stop) > resistance()) {
                double wheel = wheelMass * (rim - forward) - std::copysign(resistance(), stop);
                longitudinal = wheel / (1. + k * wheelMass);
            }
            double limit = .74 * up.impulse;
            double square = longitudinal * longitudinal + lateral * lateral;
            if (square > limit * limit) {
                double scale = limit / std::sqrt(square);
                longitudinal *= scale;
                lateral *= scale;
            }
        }
        along.apply(m, inverseMass, longitudinal);
        side.apply(m, inverseMass, lateral);
    }

    double rolling() const {
        double momentum = wheelMass * rim - along.impulse;
        return std::copysign(std::max(0., std::abs(momentum) - resistance()), momentum) / wheelMass;
    }
};
} // namespace

void Gear::takeover(Flight &flight, Surface site) {
    reset();
    auto body = flight.body();
    Motion motion{body.axes.local(flight.velocity), flight.rates};
    double clearance = Traveler::span;
    for (unsigned j = 0; j < tyres.size(); ++j) {
        auto r = tyres[j];
        Point p = body.at(r);
        double height = gap(site, p);
        clearance = std::min(clearance, height);
        compression[j] = std::max(0., -height);
        if (compression[j] > 0.) {
            // A loaded wheel in the recording is already turning.
            grounded = true;
            V3 n = body.axes.local(normal(site, p, p.z - height));
            V3 v = motion.at(r);
            rimSpeed[j] = dot(v, unit(north - n * n.y));
            landingSpeed = std::max(landingSpeed, -dot(v, n));
        }
    }
    flight.flareTrim(clearance);
}

void Gear::step(Flight &flight, const Pilot &pilot, Surface site, double dt) {
    if (crashed || dt <= 0.) {
        return;
    }
    Flight next = flight;
    next.step(pilot, dt);
    auto body = next.body();
    const auto &a = body.axes;
    Motion free{a.local(next.velocity), next.rates};
    double inverseMass = 1. / next.mass;
    auto i = next.inertia();
    V3 inverseInertia{1. / i.x, 1. / i.y, 1. / i.z};
    std::array<Contact, tyres.size()> wheel{};
    double sink = 0.;
    double caster = steering;
    bool touching = false;
    bool reject = strike(site, body);
    for (unsigned j = 0; j < tyres.size(); ++j) {
        auto r = tyres[j];
        auto p = body.at(r);
        double z = site(p.x, p.y);
        if (!(z > p.z)) {
            continue;
        }
        touching = true;
        auto &c = wheel[j];
        auto support = normal(site, p, z);
        auto n = a.local(support);
        c.depth = (z - p.z) * support.z;
        c.arm = r + n * c.depth;
        V3 v = free.at(c.arm);
        double vn = dot(v, n);
        sink = std::max(sink, -vn);
        V3 right = unit(cross(north, n), east);
        V3 forward = cross(n, right);
        double x = dot(v, right), y = dot(v, forward);
        bool front = j == 2;
        // Simulation failure envelope. Reject a wheel striking a vertical
        // step, running out of travel, or landing hard or far sideways.
        reject |= support.z < .75 || c.depth > (front ? .14 : .18) ||
                  -vn > (front ? 3. : 3.5) || std::abs(x) > 8. || y < -5.;
        if (front) {
            // A free caster follows its velocity with a finite trail.
            double target = std::clamp(std::atan2(x, std::max(.01, y)), -rad(75.), rad(75.));
            double distance = dt * std::sqrt(x * x + y * y);
            caster += (target - caster) * distance / (.12 + distance);
            forward = forward * std::cos(caster) + right * std::sin(caster);
            right = cross(forward, n);
        } else {
            // Both mains have hydraulic brakes. Mix the pedals for steering
            // as the rudder loses authority at taxi speed.
            double differential = .55 * (1. - ramp(6., 24., std::abs(y))) * pilot.yaw;
            c.brake = dt * 1800. * saturate(pilot.brake + (j ? differential : -differential));
        }
        c.speed = std::max(0., std::abs(y) - .2);
        c.rim = rimSpeed[j];
        c.wheelMass = front ? 3.2 : 5.; // wheel inertia divided by radius squared
        c.up = Axis(n, c.arm, inverseMass, inverseInertia);
        c.along = Axis(forward, c.arm, inverseMass, inverseInertia);
        c.side = Axis(right, c.arm, inverseMass, inverseInertia);
        double k = front ? 68000. : 72000.;
        double bend = 32. * c.depth * c.depth;
        double tangent = .5 * dt * k * (1. + 3. * bend);
        double loss = (front ? 4100. : 4900.) * saturate(c.depth / .018);
        c.spring = dt * (k * (1. + bend) * c.depth + tangent * vn);
        c.damping = dt * (loss + tangent);
    }

    if (reject) {
        crashed = true;
        landingSpeed = std::max(sink, -next.velocity.z);
        return;
    }

    Motion m = free;
    if (touching) {
        for (int pass = 0; pass < 6; ++pass) {
            for (auto &c : wheel) {
                if (c.depth > 0.) {
                    c.solve(m, inverseMass);
                }
            }
        }
        V3 dv = m.linear - free.linear;
        V3 dw = m.angular - free.angular;
        next.velocity += a.world(dv);
        next.rates = m.angular;
        next.acceleration += a.world(dv) / dt;
        next.load += dv.z / (dt * gravity);
        next.centre += a.world(dv) * (.5 * dt);
        next.orientation = (next.orientation * spin(dw * (.5 * dt))).normalized();
    }

    bool loaded = false;
    for (unsigned j = 0; j < tyres.size(); ++j) {
        const auto &c = wheel[j];
        if (c.depth > 0.) {
            double delta = dot(m.at(c.arm) - free.at(c.arm), c.up.linear);
            compression[j] = std::max(0., c.depth - .5 * dt * delta);
            rimSpeed[j] = c.rolling();
            loaded |= compression[j] > 0.;
        } else {
            compression[j] = 0.;
            rimSpeed[j] /= 1. + .08 * dt;
        }
    }
    if (!grounded && loaded) {
        landingSpeed = sink;
    }
    grounded = loaded;
    steering = caster;
    flight = next;
}
} // namespace fly::traveler
