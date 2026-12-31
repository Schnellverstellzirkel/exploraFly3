#pragma once
#include "sound.hpp"
#include "wing.hpp"

namespace fly::acoustics {
// A moving point at the rotor hub, observed now. Use the same air-relative
// velocity throughout the flight of each sound ray. The quadratic solves
// |offset - velocity * t| = c * t for positive time. Mirroring the velocity
// as well as the position gives the path from the earlier emission point.
class ImageSource {
    Point hub, ear;
    V3 right, velocity;
    double c, denominator, direct, envelope;

    double travel(V3 offset, V3 speed) const {
        double approach = dot(offset, speed);
        return (std::sqrt(approach * approach + denominator * norm2(offset)) - approach) /
               denominator;
    }

  public:
    ImageSource(Point source, Point listener, V3 earAxis, V3 motion, double speed)
        : hub(source), ear(listener), right(earAxis), velocity(motion), c(speed),
          denominator(c * c - norm2(motion)) {
        // Fade before the fictional supersonic boost, outside the range
        // of a single subsonic arrival. Never evaluate a singular root.
        envelope = ramp(.90, .70, length(motion) / c);
        direct = envelope > 0. ? travel(hub - ear, velocity) : 0.;
    }

    Echo reflection(Point point, V3 normal, double reflectivity) const {
        double h = dot(hub - point, normal);
        if (direct <= 0. || h <= 0. || dot(ear - point, normal) <= 0.) {
            return {};
        }
        V3 image = hub - ear - normal * (2 * h);
        V3 motion = velocity - normal * (2 * dot(velocity, normal));
        double t = travel(image, motion);
        double delay = t - direct;
        if (!(delay > 0. && delay < 1.30)) {
            return {};
        }
        double pan = dot(image - motion * t, right) / (c * t);
        double gain = reflectivity * envelope * direct / t;
        return {float(delay), float(gain * ramp(1.30, 1.02, delay)), float(pan)};
    }

    // Sample a height transect to each side of the ground track. Shift
    // the probes aft by the travel time of the return leg. A bank needs
    // both a facing slope and a foot point on the observed segment.
    // Flat water, however close, can never create a pair of side walls.
    void landscape(SoundState &s, const auto &height) const {
        if (direct <= 0.) {
            return;
        }
        V3 drift = V3{velocity.x, velocity.y, 0} / std::sqrt(denominator);
        V3 lateral = unit(cross(velocity, zenith), east);
        Point centre = ear + (hub - ear) * .5;
        double floor = height(centre);
        double gap = centre.z - floor;
        if (gap < 220.) {
            Point foot = centre - drift * gap;
            foot.z = height(foot);
            // Use a local secant of the 10 m data. The finest relief is
            // much smaller than the reflecting area at these distances.
            double gx = height(foot + east * 8.) - height(foot - east * 8.);
            double gy = height(foot + north * 8.) - height(foot - north * 8.);
            V3 normal = unit({-gx, -gy, 16.});
            double material = foot.z == 0. ? .96 : .63;
            s.echoes[0] = reflection(foot, normal, material * ramp(.55, .88, normal.z));
        }
        for (int i = 0; i < 2; ++i) {
            V3 side = lateral * (i == 0 ? -1. : 1.);
            double prior = 0., low = floor;
            for (double d : {10., 20., 36., 60., 96., 144., 208.}) {
                double high = height(centre + (side - drift) * d);
                double width = d - prior, rise = high - low;
                if (rise > .56 * width) {
                    double u = ((centre.z - low) * rise - prior * width) /
                               (width * width + rise * rise);
                    if (u > -.2 && u < 1.2) {
                        Point face = centre + side * prior;
                        face.z = low;
                        V3 normal = unit(zenith * width - side * rise);
                        double weight = ramp(-.2, .15, u) * ramp(1.2, .85, u) *
                                        ramp(.88, .55, normal.z);
                        Echo bank = reflection(face, normal, .78 * weight);
                        if (bank.strength > s.echoes[i + 1].strength) {
                            s.echoes[i + 1] = bank;
                        }
                    }
                }
                if (high >= centre.z) {
                    break;
                }
                prior = d;
                low = high;
            }
        }
    }
};
} // namespace fly::acoustics
