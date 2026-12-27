#pragma once
#include "traveler_body.hpp"

namespace fly {
// Nominal AA-5. The lift angles are effective fuselage incidences used
// by the game. They include the positive wing setting relative to the shaft.
struct Traveler {
    static constexpr double span = 378. * traveler::inch;
    static constexpr double area = 140. * .3048 * .3048;
    static constexpr double width = 40. * traveler::inch;
    static constexpr double zero = rad(-3.8);
    static constexpr double onset = rad(16.0), inverted = rad(13.0);
};
} // namespace fly
