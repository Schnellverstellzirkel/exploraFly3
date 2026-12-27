#pragma once
#include "space.hpp"
#include <cstdint>
#include <vector>

namespace fly::wyvern {
constexpr double foot = .3048;
constexpr double span = 44 * foot, length = (42 + 3. / 12) * foot, area = 355 * foot * foot;
constexpr double nose = 5.75, tail = nose - length;
constexpr double frontRotor = 5.19, rearRotor = 4.715, propRadius = 6.5 * foot;
constexpr double rearOffset = rad(42.);
// Starboard outlet. The lip is cut obliquely to the exhaust duct.
constexpr V3 pipeCenter{.824, -1.047, -.125};
constexpr double pipeRadius = .188;
constexpr V3 eye{0, -.17, 1.52};
constexpr V3 spectacleCamera{-.069, .021, .007};
constexpr V3 chartCentre{-.218, .355, 1.280};
constexpr double finTip = 3.275;
constexpr V3 finCamera{0, -5.75, finTip + .129};
constexpr V3 portCamera{-5.88, .18, .035};

// Material names cross the shader interface in wyvern.glsl.
enum Finish {
    body = 0,
    hood,
    wing,
    tailplane,
    fin,
    finlet,
    spinner,
    prop,
    exhaust,
    tyre,
    steel,
    dark,
    paint,
    rail,
    beacon,
    windscreen,
    glass,
    seat,
    clothing,
    complexion,
    hair,
    panel,
    dial,
    instrument,
    rocker,
    light,
    texturePlate,
    leather,
    placard,
    screws,
    reflector,
    seatFrame,
    cornea,
    frameResin = 34
};

struct Vertex {
    F4 point;  // xyz in metres, w material
    F4 normal; // xyz outward, w local occlusion
    F4 param;  // uv chart, moving part, detail
};

struct Model {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    uint32_t hull{}, pilot{}, chartBegin{}, inside{}, transparent{};
    uint32_t headBegin{}, headCount{}, faceEnd{};
    uint32_t beginRotors{}, endRotors{};
};

Model build();
} // namespace fly::wyvern
