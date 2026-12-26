#pragma once
#include "lettering.hpp"

namespace fly::wyvern {

// The first eight faces use the red and green channels of eight large tiles.
// Four small faces share the blue and alpha channels of each tile. Preserve
// a border around every scale for independent trilinear minification.
enum Face {
    airspeed, horizonBall, variometer, altimeter, compassCard, turnSlip, engineSpeed, radioHeight,
    torque, fuelPressure, jetTemperature, oilPressure, oilTemperature, pneumatic, clockFace,
    fuelBody, fuelInner, fuelOuter, flapPosition, trimPosition, airTemperature, oxygen, contactHeight,
    standby, loadMeter, volts, airPosition, mach, undercarriage
};
struct Faces {
    static constexpr int width = 1024, height = 512, levels = 6;
    std::vector<uint8_t> atlas;
    explicit Faces(const Lettering &type);
};
} // namespace fly::wyvern
