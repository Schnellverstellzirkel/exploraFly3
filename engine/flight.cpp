#include "flight.hpp"

namespace fly {
Airframe launch(Point position, double bearing, double slope, double bank, double speed, V3 wind,
                Pilot input) {
    Rotation path = attitude(bearing, slope, bank);
    double rho = airDensity(position.z);
    Flow f(north * speed);
    Trim t = trim(f, WindAxes(f), path.inverse() * zenith, input, rho);
    Airframe a;
    a.location = position;
    a.velocity = wind + path * f.body;
    a.pose = path * spin(east * t.alpha);
    a.wind = wind;
    a.alpha = t.alpha;
    a.thrust = t.thrust;
    a.separation = separationAt(a.alpha);
    a.load = pressureFactor(rho) * speed * speed * wing(a.alpha, a.separation).lift / gravity;
    a.power = Python(speed, rho).throttle(t.thrust);
    a.lever = a.power;
    a.rpm = Python::rpm(a.power);
    a.pathSlope = std::sin(slope);
    a.speed = speed;
    Flow start(a.pose.inverse() * (a.velocity - wind));
    a.rates =
        rateCommand(start, WindAxes(start), a.pose.inverse() * zenith, input, t, rho, a.separation);
    a.controls.stick.value = {input.pitch, input.roll, input.yaw};
    a.controls.power.value = input.boost;
    a.controls.flaps.value = input.brake;
    a.actuators = input;
    return a;
}

namespace {
void flightStep(Airframe &a, const Pilot &pilot, V3 wind, double dt, double drive) {
    double rho = airDensity(a.location.z + .5 * dt * a.velocity.z);
    if (drive > 0.) {
        rho = std::lerp(rho, 1.225, drive);
    }
    V3 up = a.pose.inverse() * zenith;
    Flow f(a.pose.inverse() * (a.velocity - wind));
    WindAxes axes(f);
    const Pilot targetStick = recoveryInput(pilot, f, axes, up, a.separation, a.rates, rho);
    const Pilot command = a.controls.update(targetStick, .5 * dt);
    a.actuators = a.controls.update(targetStick, .5 * dt);
    // Transport the last commanded flight path through bank and power
    // changes. Release this assist before a stall, around the vertical,
    // in free glide, and as soon as the pilot takes over the pitch axis.
    double slope = dot(up, axes.along);
    if (std::abs(command.pitch) > .005 || command.level || !command.cruise || f.speed < 90. ||
        std::abs(slope) > .6 || std::abs(a.pathSlope - slope) > .12) {
        a.pathSlope = slope;
    }
    Trim t = trim(f, axes, up, command, rho, f.speed * (a.pathSlope - slope));
    Python engine(f.speed, rho);
    double target = engine.throttle(t.thrust);
    a.lever = target;
    double lag = target > a.power ? 1.1 : .55;
    double power = a.power + (target - a.power) * -std::expm1(-dt / lag);
    double rpm = Python::rpm(power);
    a.rotorPhase = std::fmod(a.rotorPhase + (a.rpm + rpm) * (pi / 60.) * dt, 2 * pi);
    t.thrust = engine.output(.5 * (a.power + power));
    t.alpha = incidence(t, pressureFactor(rho) * f.section * f.section, command.pitch);
    a.power = power;
    a.rpm = rpm;
    V3 requested = rateCommand(f, axes, up, command, t, rho, a.separation);
    V3 rates = a.rates + (requested - a.rates) * (-std::expm1(-dt / rateTime));
    Rotation next = advance(a.pose, a.rates, rates, dt);
    Rotation middle = advance(a.pose, a.rates, (rates + a.rates) * .5, dt * .5);
    V3 acceleration = (middle * north) * t.thrust - zenith * gravity;
    Flow half(middle.inverse() * (a.velocity - wind + acceleration * (.5 * dt)));
    auto advanceAir = [&](double alpha, double detached, double seconds) {
        Polar p = wing(alpha, detached, command.brake);
        return deflect(half, p, rho, seconds);
    };
    // In attached flow solve α_mid = α_in − dt/2 k |v| slope (α_mid − α₀).
    // This removes a systematic sink from sampling lift before it turns
    // the velocity. Use midpoint speed, including half the drag loss.
    double k = pressureFactor(rho) * dt * .5;
    double drag = wing(f.alpha, a.separation, command.brake).drag;
    double alpha = Wyvern::zero +
                   (half.alpha - Wyvern::zero) /
                       (1. + k * half.section * Wyvern::liftSlope / (1. + k * half.speed * drag));
    if (a.separation > 1.e-6 || separationAt(alpha) > 0.) {
        alpha = Flow(advanceAir(half.alpha, a.separation, .5 * dt).body).alpha;
    }
    double detached = separationStep(a.separation, f.alpha, alpha, f.speed, .5 * dt);
    ForceStep change = advanceAir(alpha, detached, dt);
    translate(a, middle * (change.body - half.body), acceleration, dt);

    a.pose = next;
    a.rates = rates;
    Flow after(next.inverse() * (a.velocity - wind));
    a.separation = separationStep(a.separation, f.alpha, after.alpha, f.speed, dt);
    a.alpha = after.alpha;
    a.beta = after.beta;
    a.load = change.load;
    a.speed = after.speed;
    a.thrust = t.thrust;
    a.wind = wind;
}

// The exploration drive transports the whole velocity frame. It scales
// air-relative travel without feeding a fictitious dynamic pressure into
// the propeller or the wing solver. The kinematics seen by the world,
// contacts, instruments and camera stay in physical metres and seconds.
double driveRatio(double deployment, double altitude) {
    return std::lerp(1., 3. * speedOfSound(altitude) / Trim::cruiseSpeed, ramp(0., 1., deployment));
}
} // namespace

void integrate(Airframe &a, const Pilot &pilot, V3 wind, double dt) {
    if (dt <= 0.) {
        return;
    }
    bool engage = pilot.surge && pilot.brake <= .01;
    if (!engage && a.boost <= 0.) {
        flightStep(a, pilot, wind, dt, 0.);
        return;
    }

    double previous = a.boost;
    double duration = engage ? 1.15 : (pilot.brake > .01 ? .32 : .72);
    a.boost = saturate(previous + (engage ? dt : -dt) / duration);
    double drive = ramp(0., 1., .5 * (previous + a.boost));
    Point origin = a.location;
    V3 initial = a.velocity;
    a.velocity = wind + (initial - wind) / driveRatio(previous, origin.z);
    Pilot demand = pilot;
    if (engage) {
        demand.cruise = true;
        demand.boost = 1.;
    }
    flightStep(a, demand, wind, dt, drive);

    // Regulate the manoeuvring speed as the drive deploys. The final
    // five percent phase-locks to the local Mach target. Use an exponential
    // endpoint so a fractional lookahead converges to the same velocity.
    double retain = std::exp(-13. * drive * dt) * (1. - ramp(.95, 1., std::min(previous, a.boost)));
    double speed = std::lerp(Trim::cruiseSpeed, a.speed, retain);
    V3 direction = unit(a.velocity - wind, a.pose * north);
    auto travel = [&](double altitude) {
        a.speed = speed * driveRatio(a.boost, altitude);
        a.velocity = wind + direction * a.speed;
        a.location = origin + (initial + a.velocity) * (.5 * dt);
    };
    travel(origin.z);
    travel(a.location.z);
}
} // namespace fly
