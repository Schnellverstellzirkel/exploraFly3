#pragma once
#include "rotation.hpp"
#include "rates.hpp"

namespace fly {
struct Airframe : Kinematics {
    Rotation pose;
    V3 rates;
    Controls controls;
    double separation{};
    Pilot actuators;
    double load{}, thrust{}, speed{}, alpha{}, beta{};
    V3 wind;
    double power{}, rpm{}, rotorPhase{}; // fraction, propeller rev/min, front angle in radians
    double pathSlope{};                  // sine of last commanded flight-path angle
    double lever{-1.};                   // cockpit power lever before engine lag, 0 to 1
    double boost{};                      // continuous deployment, 0..1
};

Airframe launch(Point position, double bearing, double slope = 0., double bank = 0.,
                double speed = Trim::cruiseSpeed, V3 wind = {}, Pilot input = {});
void integrate(Airframe &a, const Pilot &pilot, V3 wind, double dt);
} // namespace fly
