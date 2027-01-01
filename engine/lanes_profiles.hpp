#pragma once
#include "space.hpp"
#include <algorithm>
#include <cmath>

namespace fly::lanes::profile {
struct Approach {
    double offset, width;
};

struct Span {
    Point centre;
    V3 axis;
    double grade, curve, metres, longest, width;
    bool steel;
    Approach links[4]; // one and two station spacings beyond each abutment
    double dash[2]{-1., -1.}; // outward edge marking phase, negative when absent

    double spacing{10.};
    // Adjacent decks can meet at a common cross section, midway along
    // the connecting lane. Zero reach leaves an ordinary bank approach.
    struct Joint {
        double reach, offset, height, width, yaw;
    };
    Joint joins[2]{};

    double profile(double t) const { return (curve * t + grade) * t; }

    Approach section(int side, double s) const {
        auto pair = &links[side > 0 ? 2 : 0];
        double u = std::clamp(s / spacing, 0., 2.);
        double offset =
            pair[0].offset * u + (pair[1].offset - 2. * pair[0].offset) * .5 * u * (u - 1.);
        double metresWide = u < 1. ? std::lerp(width - .84, pair[0].width, u)
                                   : std::lerp(pair[0].width, pair[1].width, u - 1.);
        return {offset, metresWide};
    }

    double top(int side, double s, double ground, double reach = 20.) const {
        double t = std::clamp(s / reach, 0., 1.);
        return std::lerp(profile(side), ground - .24, t * t * (3. - 2. * t));
    }
};

inline constexpr Span spans[] = {
#include "lanes_spans.inc"
};

// The beam profiles above are also used by the offline grade and guardrail
// fits. Short crossings span existing breaks and need only a runtime setback.
inline constexpr Span crossings[] = {
#include "lanes_slabs.inc"
};
} // namespace fly::lanes::profile
