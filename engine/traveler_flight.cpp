#include "traveler_flight.hpp"
#include "approach_track.hpp"
#include "traveler_disk.hpp"
#include "traveler_wing.hpp"
#include "wing.hpp"

namespace fly::traveler {
namespace {
constexpr double gross = 2200. * .45359237;
constexpr double span = Traveler::span, area = Traveler::area, chord = area / span;
constexpr double diameter = 73. * inch, shaftInertia = 3.5;
constexpr double ratedSpeed = ratedRpm * pi / 30.;
constexpr double pitchStability = .94;
constexpr double downwash = .08;
constexpr double manoeuvring = 122. * .44704;

// AA-5, gross weight, calibrated airspeed. Estimate a linear attached
// polar through the common wing datum, then let each half stall separately.
constexpr double peak(double mph) {
    double v = mph * .44704;
    return gross * gravity / (.5 * 1.225 * v * v * area);
}

double incidence(double cl, double flap) {
    return Traveler::zero - flap * rad(4.) +
           Traveler::onset * cl / std::lerp(peak(62.), peak(58.), flap);
}

double drag(double cl, double flap) {
    return .0256 + .0635 * cl * cl + flap * (.015 + .039 * flap);
}

// Fixed pitch. Fit the static RPM, climb and cruise data directly in
// nD and V, avoiding a singular advance ratio at zero RPM. The previous
// optical estimate of blade loading under-predicts high-speed shaft work.
DiskLoad propeller(double omega, double axial, double rho) {
    double u = omega * (diameter / (2 * pi)), v = std::max(0., axial);
    double windmill = ramp(.835, 1.16, v / std::max(.01, u));
    double ct = .1272 * u * u - .1336 * u * v + .030 * v * v;
    double cp = .0625 * u * u - .0294 * v * v;
    double thrust = std::lerp(ct, -.031 * v * v, windmill);
    double torque = std::lerp(cp, -.004 * v * v, windmill);
    double induced = std::sqrt(.25 * v * v + (2. / pi) * thrust) - .5 * v;
    double scale = rho * diameter * diameter;
    return {scale * thrust, scale * diameter / (2 * pi) * torque, induced};
}

double engine(double omega, double rho, double lever) {
    // Normally aspirated, push-pull throttle. Pumping loss rises with RPM.
    double speed = omega / ratedSpeed;
    double idle = .08 - .22 * (speed - .24);
    double full = 1.14 * rho / 1.225 - .14;
    double opening = 2.65 * lever / (1. + 1.65 * lever);
    double torque = std::lerp(idle, full, opening) - 6. * std::max(0., speed - 1.);
    return ratedTorque * torque;
}

double asymmetry(double thrust, double sine) {
    // The descending blade does more work at positive incidence.
    return .16 * diameter * std::max(0., thrust) * sine;
}

double control(double x) { return std::clamp(x, -1., 1.); }
} // namespace

struct Flight::Change {
    V3 acceleration{}, angular{};
    double shaft{}, power{}, induced{}, load{};
    std::array<double, 2> wake{};
};

V3 Flight::inertia() const {
    // Representative single-engine inertia tensor at 2,200 lb in
    // slug ft², converted and rescaled for the current load.
    return V3{1335., 902., 1922.} * (1.35581795 * mass / gross);
}

Flight::Change Flight::forces(V3 command) const {
    Change out;
    auto v = orientation.inverse() * velocity;
    double rho = airDensity(site + centre.z);
    double speed = length(v), inverse = 1. / std::max(2., speed);
    double qS = .5 * rho * area * norm2(v);
    auto disk = propeller(radiansPerSecond, v.y, rho);
    double torque = engine(radiansPerSecond, rho, throttle);
    out.shaft = (torque - disk.torque) / shaftInertia;
    out.power = std::max(0., torque * radiansPerSecond / ratedPower);
    out.induced = disk.induced;

    V3 force = north * disk.thrust;
    V3 moment = -north * torque;
    double slip = v.x * inverse;
    // Right, forward, up. A right roll lowers the starboard half and
    // increases its incidence. Its induced drag acts at the same arm.
    for (unsigned j = 0; j < 2; ++j) {
        double side = j ? 1. : -1.;
        double arm = side * .225 * span;
        double y = v.y + arm * rates.z, z = v.z - arm * rates.y;
        double flow = std::sqrt(y * y + z * z);
        double h = 1. / std::max(.01, flow);
        double s = -z * h, c = y * h;
        double effective = std::atan2(-z, y) - Traveler::zero + flaps * rad(4.) +
                           side * rad(3.) * slip;
        double onset = effective < 0. ? Traveler::inverted : Traveler::onset;
        // A first-order separation state in convective time gives a
        // different load on entry and recovery, including rolling stalls.
        double target = ramp(onset, onset + rad(8.), std::abs(effective));
        out.wake[j] = (target - wake[j]) * std::max(flow, 8.) / (3. * chord);
        double detached = std::max(wake[j], ramp(rad(23.), rad(40.), std::abs(effective)));
        double attached = std::lerp(peak(62.), peak(58.), flaps) *
                          std::clamp(effective, -Traveler::inverted, Traveler::onset) /
                          Traveler::onset;
        double aileron = side * command.y;
        double delta = aileron * (aileron > 0. ? -rad(15.) : -rad(7.5));
        double cl = std::lerp(attached, 1.84 * s * c, detached) +
                    1.32 * delta * (1. - .65 * detached);
        double cd = drag(cl, flaps) + detached * (1.76 * s * s + .065 * (1. - c));
        V3 half = V3{0., s * cl - c * cd, c * cl + s * cd} * (.25 * rho * area * flow * flow);
        force += half;
        moment += cross(east * arm, half);
    }

    // Let about a quarter of the tail see the fully developed slipstream.
    // The local flow can still load the rudder at very low forward speed.
    double wash = std::max(0., disk.induced) * (std::max(0., v.y) + disk.induced);
    double tailFlow = norm2(v) + wash;
    double qTail = .5 * rho * area * tailFlow;
    double tailInverse = 1. / std::sqrt(std::max(4., tailFlow));
    double sine = -v.z * inverse;
    double elevator = command.x * (command.x > 0. ? rad(30.) : rad(20.));
    elevator = std::clamp(elevator + rad(13.) * control(trim), -rad(20.), rad(30.));
    double pitch = balance.x - pitchStability * sine - downwash * flaps;
    double tail = .70 * elevator - 26. * rates.x * chord * .5 * tailInverse;
    moment.x += chord * (qS * pitch + qTail * tail);
    moment.y += qS * span * balance.y;
    moment.z += qS * span * (balance.z - .09 * rates.z * span * .5 * inverse) +
                asymmetry(disk.thrust, sine);

    constexpr V3 fin{0., -3.72, .48};
    double lateral = (v + cross(rates, fin)).x * tailInverse;
    double rudder = rad(25.) * command.z;
    V3 sideForce = -east * (qTail * (.255 * lateral + .115 * rudder));
    force += sideForce - east * (qS * .31 * slip);
    moment += cross(fin, sideForce);

    V3 tensor = inertia();
    V3 momentum = hadamard(tensor, rates) + north * (shaftInertia * radiansPerSecond);
    moment -= cross(rates, momentum);
    out.angular = {moment.x / tensor.x, moment.y / tensor.y, moment.z / tensor.z};
    out.acceleration = orientation * (force / mass) - zenith * gravity;
    out.load = force.z / (mass * gravity);
    return out;
}

void Flight::setTrim(double alpha) {
    // One mechanical trim setting for the starting condition. No subsequent
    // tracking of attitude, airspeed, altitude or the recorded trajectory.
    double rho = airDensity(site + centre.z);
    double scale = std::max(1., .5 * rho * area * norm2(velocity) * span);
    double axial = dot(orientation * north, velocity);
    auto disk = propeller(radiansPerSecond, axial, rho);
    balance = {pitchStability * std::sin(alpha) + downwash * flaps,
               engine(radiansPerSecond, rho, throttle) / scale,
               -asymmetry(disk.thrust, std::sin(alpha)) / scale};
    auto initial = forces(stick.value);
    acceleration = initial.acceleration;
    load = initial.load;
    power = initial.power;
    induced = initial.induced;
}

void Flight::takeover(const ApproachView &view, double elevation) {
    *this = {};
    auto b = view.body();
    centre = b.centre;
    auto a = b.axes;
    orientation = attitude(std::atan2(a.forward.x, a.forward.y), std::asin(control(a.forward.z)),
                           std::atan2(-a.right.z, a.up.z));
    site = elevation;
    velocity = view.velocity;
    rates = view.rates;
    phase = view.phase;
    radiansPerSecond = view.radiansPerSecond;
    aim = view.aim;
    stick.value = {aim.y, aim.x, 0.};
    throttle = aim.z;
    flaps = flapTarget = aim.w;
    double rho = airDensity(site + centre.z);
    double cl = mass * gravity / std::max(1., .5 * rho * area * norm2(velocity));
    setTrim(incidence(std::min(cl, .95 * peak(62.)), flaps));
    // Keep the existing audio load estimate continuous at the cut.
    auto disk = diskLoad(radiansPerSecond, dot(a.forward, velocity), rho);
    power = std::max(0., disk.torque * radiansPerSecond / ratedPower);
    induced = disk.induced;
}

void Flight::flareTrim(double clearance) {
    // Inside a chord of the ground, the flare can carry the aircraft
    // below its trimmed approach speed. A pilot holding the yoke back
    // does not imply trim for sustained flight at touchdown speed.
    double approach = pitchStability * std::sin(incidence(peak(75.), flaps)) + downwash * flaps;
    balance.x = std::lerp(std::min(balance.x, approach), balance.x, ramp(.20, chord, clearance));
}

void Flight::reset(Point origin, double heading, double elevation, double speed, double massKg) {
    *this = {};
    centre = origin;
    site = elevation;
    mass = std::clamp(massKg, 680., gross);
    speed = std::clamp(speed, 32., 75.);
    velocity = attitude(heading) * north * speed;
    double rho = airDensity(site + centre.z);
    double qS = .5 * rho * area * speed * speed;
    // Resolve thrust along and normal to the flight path. At a feasible
    // trim, no lift or drag remains to accelerate the aircraft.
    double lift = mass * gravity, alpha{}, thrust{};
    for (int i = 0; i < 6; ++i) {
        alpha = incidence(std::clamp(lift / qS, 0., peak(62.)), 0.);
        thrust = qS * drag(lift / qS, 0.) / std::cos(alpha);
        lift = mass * gravity - thrust * std::sin(alpha);
    }
    orientation = attitude(heading, alpha);
    double axial = speed * std::cos(alpha);
    auto solve = [](double high, auto residual) {
        double low = 0.;
        for (int i = 0; i < 42; ++i) {
            double mid = .5 * (low + high);
            if (residual(mid) < 0.) {
                low = mid;
            } else {
                high = mid;
            }
        }
        return .5 * (low + high);
    };
    radiansPerSecond = solve(1.06 * ratedSpeed, [&](double w) {
        return propeller(w, axial, rho).thrust - thrust;
    });
    double torque = propeller(radiansPerSecond, axial, rho).torque;
    throttle = solve(1., [&](double lever) {
        return engine(radiansPerSecond, rho, lever) - torque;
    });
    aim.z = float(throttle);
    setTrim(alpha);
}

void Flight::integrate(const Flight &sample, const Change &change, double dt) {
    centre += sample.velocity * dt;
    acceleration = change.acceleration;
    velocity += acceleration * dt;
    V3 next = rates + change.angular * dt;
    orientation = advance(orientation, rates, next, dt);
    rates = next;
    phase += sample.radiansPerSecond * dt;
    radiansPerSecond = std::max(0., radiansPerSecond + change.shaft * dt);
    load = change.load;
    for (unsigned j = 0; j < 2; ++j) {
        wake[j] = saturate(wake[j] + change.wake[j] * dt);
    }
    separation = .5 * (wake[0] + wake[1]);
}

void Flight::step(const Pilot &input, double dt) {
    if (dt <= 0.) {
        return;
    }
    // Finite pilot effort against hinge moments proportional to dynamic
    // pressure. Use design manoeuvring speed as a scale for the estimate.
    double pressure = airDensity(site + centre.z) * norm2(velocity);
    double travel = std::min(1., 1.225 * manoeuvring * manoeuvring / std::max(1., pressure));
    auto axis = [travel](double x) { return std::clamp(x, -travel, travel); };
    V3 command = {axis(input.pitch), axis(input.roll), axis(input.yaw)};
    auto previous = stick.value;
    auto current = stick.approach(command, 32., dt);
    auto mid = (previous + current) * .5;
    double lever = std::clamp(input.boost - saturate(input.brake), -1., 1.);
    throttle = saturate(throttle + lever * dt / 1.5);
    flaps += std::clamp(saturate(flapTarget) - flaps, -dt / 5., dt / 5.);
    aim = pack({current.y, current.x, throttle}, flaps);

    // Explicit midpoint for translation, angular dynamics and shaft work.
    Flight half = *this;
    half.integrate(*this, forces(mid), .5 * dt);
    Change change = half.forces(mid);
    integrate(half, change, dt);
    double response = 1. - std::exp(-dt / .10);
    power = std::lerp(power, change.power, response);
    induced = std::lerp(induced, change.induced, response);
}
} // namespace fly::traveler
