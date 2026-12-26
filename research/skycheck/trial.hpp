#pragma once
#include "space.hpp"

namespace skycheck {
struct Trial {
    fly::F4 ray, sun;
    double height, receiver, elevation, azimuth;
    struct Result { fly::F4 camera, water, other; } result;
};
} // namespace skycheck
