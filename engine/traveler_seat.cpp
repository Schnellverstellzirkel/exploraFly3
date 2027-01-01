#include "traveler_seat.hpp"
#include "wing.hpp"

namespace fly::traveler {
namespace {
// Median body-relative mount of the 930 Kerrville poses. The lever is
// the estimated neck-to-lens vector in head axes, in metres.
constexpr V3 eye{-.28830, -.23506, .65102};
constexpr V3 neutral{rad(.608), rad(-.061), rad(3.171)};
constexpr V3 lever{0., .115, .105};

Axes pose(V3 angles) {
    return orientation(angles.z, angles.x, angles.y);
}

Axes relative(const Axes &a, const Axes &b) {
    return {a.local(b.right), a.local(b.forward), a.local(b.up)};
}

// Shortest small rotation between adjacent samples, in their parent axes.
V3 increment(const Axes &a, const Axes &b) {
    V3 v = .5 * (cross(a.right, b.right) + cross(a.forward, b.forward) + cross(a.up, b.up));
    double s = length(v);
    return s > 1.e-8 ? v * (std::asin(std::min(1., s)) / s) : v;
}

V3 leverChange(const Axes &head) {
    return head.world(lever) - pose(neutral).world(lever);
}

// Readout slopes are in seconds across each dimension. In the fitted
// poses the vertical component tracks about 2/3 of the head's bank.
V3 readout(double bank) {
    double angle = .66 * bank;
    return {-.01283 * std::cos(angle) * (1920. / 1575.),
            (.00007 + .01283 * std::sin(angle)) * (1080. / 1575.), 0.};
}

double limit(double x, double bound) {
    return x / std::sqrt(1. + (x / bound) * (x / bound));
}

// Keep the entire measured range linear, soften the remaining travel.
double travel(double x, double free, double extra) {
    double d = std::clamp(x, -free, free);
    return d + limit(x - d, extra);
}

// Relative motion under base excitation. Exact damped oscillator for
// piecewise constant acceleration at the seat, including fractional ticks.
void displace(Spring<V3> &motion, V3 acceleration, double dt) {
    constexpr double omega = 2. * pi * 4.8, decay = .55 * omega;
    const double damped = std::sqrt(omega * omega - decay * decay);
    double gain = std::exp(-decay * dt);
    double c = gain * std::cos(damped * dt), s = gain * std::sin(damped * dt) / damped;
    V3 target = -acceleration / (omega * omega);
    V3 x = motion.value - target;
    motion.value = target + x * (c + decay * s) + motion.rate * s;
    motion.rate = motion.rate * (c - decay * s) - x * (omega * omega * s);
}
} // namespace

void Seat::start(V3 rates, double phase) {
    *this = {};
    previousRates = rates;
    gaze.value = neutral;
    scan.value = readout(neutral.y);
    fov = 2. * std::atan(540. / 1575.);
    nearPlane = .025;
    breath = phase;
    seed = unsigned(1000000. * (1. + std::sin(breath)));
}

void Seat::reset(const Flight &flight) {
    start(flight.rates, flight.phase);
}

void Seat::takeover(const ApproachView &current, const ApproachView &adjacent, double deltaSeconds) {
    start(current.rates, current.phase);
    const auto &camera = current.camera;
    fov = camera.verticalFov;
    nearPlane = camera.nearPlane;
    offsetX = camera.offsetX;
    offsetY = camera.offsetY;
    auto b = current.body();
    auto head = relative(b.axes, camera.axes);
    V3 offset = b.axes.local(camera.eye - b.centre);
    shoulder.value = offset - eye - leverChange(head);
    double pitch = std::asin(head.forward.z);
    double yaw = std::atan2(head.forward.x, head.forward.y);
    gaze.value = {pitch, std::atan2(-head.right.z, head.up.z), yaw};
    if (current.radiansPerSecond > 0.) {
        scan.value = V3{current.sweepX, current.sweepY, 0.} / current.radiansPerSecond;
    }
    if (std::abs(deltaSeconds) < 1.e-8) {
        return;
    }
    if (adjacent.radiansPerSecond > 0.) {
        V3 next = V3{adjacent.sweepX, adjacent.sweepY, 0.} / adjacent.radiansPerSecond;
        scan.rate = (next - scan.value) / deltaSeconds;
    }
    // Flight inherits a smoothed body velocity. Carry the remaining
    // observed velocity at the eye, including its rotational lever arm.
    V3 velocity = (adjacent.camera.eye - camera.eye) / deltaSeconds;
    V3 v = b.axes.local(velocity - current.velocity) - cross(current.rates, offset);
    V3 w = b.axes.local(increment(camera.axes, adjacent.camera.axes)) / deltaSeconds - current.rates;
    if (norm2(v) > 1.) {
        // The last frame holds still while the shaft keeps turning.
        // A held or partially held sample only constrains relative motion.
        auto next = adjacent.body();
        v = (next.axes.local(adjacent.camera.eye - next.centre) - offset) / deltaSeconds;
        w = increment(head, relative(next.axes, adjacent.camera.axes)) / deltaSeconds;
    }
    residual = v - cross(w, head.world(lever));
    double rollRate = dot(w, {std::sin(yaw), std::cos(yaw), 0.}) / std::cos(pitch);
    gaze.rate = {dot(w, {std::cos(yaw), -std::sin(yaw), 0.}), rollRate,
                 std::sin(pitch) * rollRate - w.z};
}

void Seat::step(const Flight &flight, const Gear &gear, double dt) {
    if (gear.crashed || dt <= 0.) {
        return;
    }
    auto vary = [&] {
        seed = 1664525u * seed + 1013904223u;
        return double(seed >> 8) * (2. / 16777216.) - 1.;
    };
    auto a = flight.orientation.axes();
    V3 up = a.local(zenith);
    V3 w = flight.rates;
    V3 specific = a.local(flight.acceleration) + gravity * up;
    V3 excitation = specific - gravity * zenith + cross((w - previousRates) / dt, eye) +
                    cross(w, cross(w, eye));
    previousRates = w;
    // Small loaded-tyre runout excites the same compliance as bumps.
    // Stop and wheel lock naturally remove the cyclic contribution.
    if (gear.grounded) {
        for (unsigned j = 0; j < wheels.size(); ++j) {
            double spin = gear.rimSpeed[j] / (j == 2 ? .16 : .19);
            wheels[j] += spin * dt;
            double normal = ramp(0., .03, gear.compression[j]);
            double force = normal * std::min(2., .000060 * spin * spin) * std::sin(wheels[j] + j);
            excitation += V3{.25 * tyres[j].x, .20 * tyres[j].y, .60} * force;
        }
    }
    // Unresolved airframe excitation, sampled independently of display
    // rate. Vibration from the tread and separated flow rises with speed.
    if (elapsed + 1.e-10 >= nextVibration) {
        vibration = {vary(), vary(), vary()};
        nextVibration += 1. / 48.;
    }
    double speed = saturate(norm2(flight.velocity) / (42. * 42.));
    double engine = ramp(0., 240., flight.radiansPerSecond);
    double amplitude = .16 * engine + speed * (.34 + .8 * flight.separation);
    if (gear.grounded) {
        amplitude += .58 * ramp(0., 25., length(flight.velocity));
    }
    displace(deflection, excitation + vibration * amplitude, dt);

    // Independent, low-amplitude fixation changes drive the neck and
    // shoulders through their own response times. No render-frame noise.
    if (elapsed >= nextFixation) {
        fixation = {vary(), vary(), vary()};
        nextFixation += .62 + .34 * vary();
    }
    elapsed += dt;
    // Let the measured posture persist through the cut. Allow the
    // acquired turn rate to settle before actively re-centring.
    double recovery = ramp(.25, 1.25, elapsed);
    double breathe = std::sin(breath + 2. * pi * .26 * elapsed);
    shoulder.approach({.008 * fixation.z, .004 * breathe + .006 * fixation.x,
                       .0025 * breathe + .003 * fixation.y},
                      2.5 + 2.5 * recovery, dt);
    // A little horizon compensation, look into turns, nod under braking.
    // Use body projections rather than extracting bank near the poles.
    V3 load = specific / gravity - zenith;
    V3 aim{limit(-.085 * up.y - .055 * w.x - .035 * load.y - .010 * load.z, rad(3.5)),
           limit(.25 * up.x - .050 * w.y + .025 * load.x, rad(6.)),
           limit(-.30 * w.z - .09 * up.x, rad(7.))};
    V3 attention = hadamard(fixation, {rad(.55), rad(.82), rad(1.10)});
    auto error = neutral + aim + attention - gaze.value;
    gaze.approach(gaze.value + error * (.22 + .78 * recovery), 3.2 + 4.3 * recovery, dt);
    scan.approach(readout(gaze.value.y), 12., dt);
}

ApproachView Seat::view(const Flight &flight, double compensation) const {
    // Residual shaft and firing-order motion at the camera. Use the
    // simulated crank phase, including in an interpolated view.
    double drive = ramp(0., .18, elapsed) * ramp(0., 180., flight.radiansPerSecond) *
                   (.40 + .60 * saturate(flight.power));
    double once = drive * std::sin(flight.phase);
    double twice = drive * std::sin(2. * flight.phase);
    V3 flex = deflection.value;
    V3 tilt{limit(.75 * flex.z - .85 * flex.y, rad(1.2)), limit(.90 * flex.x, rad(1.2)),
            limit(.90 * flex.x + .50 * flex.y, rad(1.2))};
    auto head = pose(gaze.value + tilt + V3{.00016 * twice, .00013 * once, .00009 * once});
    // The acquired velocity is the homogeneous response of a separate
    // critical mode so it does not excite additional seat rotation.
    V3 inherited = residual * (elapsed * std::exp(-20. * elapsed));
    V3 d = shoulder.value + inherited + flex + leverChange(head) +
           V3{.00009 * once, .00005 * twice, .00011 * twice};
    V3 position = eye + V3{travel(d.x, .044, .026), travel(d.y, .042, .033),
                           travel(d.z, .023, .022)};
    auto b = flight.body();
    Axes axes{b.axes.world(head.right), b.axes.world(head.forward), b.axes.world(head.up)};
    ApproachView out;
    out.camera = {b.at(position), axes, fov, nearPlane, offsetX, offsetY};
    out.cabin = {true, true, b.cabinOrigin(), b.reference()};
    out.compensation = compensation;
    out.phase = flight.phase;
    out.radiansPerSecond = flight.radiansPerSecond;
    out.sweepX = scan.value.x * flight.radiansPerSecond;
    out.sweepY = scan.value.y * flight.radiansPerSecond;
    out.velocity = flight.velocity;
    out.rates = flight.rates;
    out.aim = flight.aim;
    return out;
}
} // namespace fly::traveler
