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
    Approach links[4]; // at 10 and 20 m beyond each abutment

    double profile(double t) const { return (curve * t + grade) * t; }

    Approach section(int side, double s) const {
        auto pair = &links[side > 0 ? 2 : 0];
        double u = .1 * std::clamp(s, 0., 20.);
        double offset =
            pair[0].offset * u + (pair[1].offset - 2. * pair[0].offset) * .5 * u * (u - 1.);
        double metresWide = u < 1. ? std::lerp(width - .84, pair[0].width, u)
                                   : std::lerp(pair[0].width, pair[1].width, u - 1.);
        return {offset, metresWide};
    }

    double top(int side, double s, double ground) const {
        double t = std::clamp(s / 20., 0., 1.);
        return std::lerp(profile(side), ground - .24, t * t * (3. - 2. * t));
    }
};

inline constexpr Span spans[] = {
#include "lanes_spans.inc"
};
} // namespace fly::lanes::profile
