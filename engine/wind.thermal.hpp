#pragma once
#include "wind.modes.hpp"

namespace fly::atmosphere {
// A sunlit source and its rising plume. Derivatives are with respect to
// height above that source. Everything is expressed in SI units.
struct Thermal {
    double depth, width, velocity, period, phase;
    V3 tilt;

    static constexpr double top = 1. / 1.1;

    // Maximum support including width scatter of up to 16%.
    static constexpr double extent = .19;

    V3 sample(V3 displacement, double seconds) const {
        double h = displacement.z, t = h / depth;
        if (!(t > 0 && t < top)) {
            return {};
        }
        V3 r = displacement - tilt * h;
        r.z = 0;
        double radius = depth * extent;
        if (norm2(r) >= radius * radius) {
            return {};
        }
        // The positive core radius is half this support radius. Round off
        // the cube-root singularity in the first 3% of the layer, matching
        // value, slope and curvature at the end of the cubic transition.
        double base = std::max(0., 1. - t / .03);
        double height = t + .01 * base * base * base;
        double c = std::cbrt(height);
        radius = .204 * width * depth * c * (1. - .25 * t);
        double q = norm2(r) / (radius * radius);
        if (q >= 1.) {
            return {};
        }
        double dc = (1. - base * base) / (3. * height * depth);
        double dr = dc - .25 / ((1. - .25 * t) * depth); // d(log radius)/dh
        // A recurring pulse travels up the plume, with independent
        // timing for every source. Smoothstep at the base and inversion.
        constexpr double rise = 2.;
        Pulse pulse(phase + (seconds - h / rise) / period);
        double f = .5 + .5 * pulse.cosine;
        double life = 1. - f * f;
        double dlife = -2. * pi * f * pulse.sine / (rise * period);
        double edge = std::min({1., t / .05, (top - t) / .12});
        double window = edge * edge * (3 - 2 * edge);
        double dw = 6 * edge * (1 - edge) * (t < .05 ? 1. / .05 : -1. / .12) / depth;

        // The area mean over the rising core equals (3/4)^3 of its
        // central velocity. Differentiate the full vertical envelope.
        double scale = velocity * c / (.75 * .75 * .75);
        double peak = scale * (1. - 1.1 * t) * window * life;
        double derivative = peak * dc + scale * ((1. - 1.1 * t) * (window * dlife + dw * life) -
                                                 1.1 / depth * window * life);

        // Mass streamfunction 0.5 peak r² (1-q)^3. A volume-preserving
        // shear tilts the column, including the horizontal velocity.
        double a = 1. - q;
        double vertical = peak * a * a * (1. - 4. * q);
        double radial = -.5 * a * a * (derivative * a + 6. * peak * q * dr);
        return (zenith + tilt) * vertical + r * radial;
    }
};
} // namespace fly::atmosphere
