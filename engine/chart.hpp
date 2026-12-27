#pragma once
#include "space.hpp"
#include <array>
#include <cstddef>

namespace fly {
// Navigation is in horizontal world metres. Do not recover the ground track
// from cockpit heading, slip angle or the (possibly head-tracked) camera.
struct MovingChart {
    static constexpr unsigned side = 512;
    static constexpr double spacing = 20., range = spacing * side, metresPerUnit = 10.;
    static constexpr size_t segments = 16;

    struct Display {
        F4 atlas;  // ownship uv, chart-to-atlas scale, number of active trail segments
        F4 motion; // ground track unit vector, km/h, track in degrees
        std::array<F4, segments> trail; // chart units from ownship, newest first
    };

    Point anchor{}, last{};
    V3 track = north;
    std::array<Point, segments> path{};
    size_t count{};
    double epoch{}, distance{};
    bool located{}, cached{};

    void observe(Point p, V3 v, V3 nose, double time) {
        double dt = time - epoch;
        V3 step = p - last;
        double speed = std::hypot(v.x, v.y);
        double length = std::hypot(step.x, step.y);
        bool jump = !located || dt < 0 || dt > 1 || norm2(step) > std::pow(25 + 1500 * dt, 2);
        // Keep a defined up direction through a vertical climb.
        if (speed >= 1.) {
            track = {v.x / speed, v.y / speed, 0.};
        } else if (jump) {
            track = unit({nose.x, nose.y, 0.});
        }
        if (jump) {
            distance = 0;
            count = 0;
        } else if (length > 0) {
            // Fixed arc-length samples, independent of the refresh rate.
            constexpr double interval = 125.;
            for (double d = interval - distance; d <= length; d += interval) {
                if (count < segments) {
                    ++count;
                }
                std::move_backward(path.begin(), path.begin() + count - 1, path.begin() + count);
                path[0] = last + step * (d / length);
            }
            distance = std::fmod(distance + length, interval);
        }
        last = p;
        epoch = time;
        located = true;
    }

    // Keep an atlas guard wider than the furthest rotated screen corner.
    // Re-centre on a whole texel so overlapping terrain never changes phase.
    bool centre(Point origin) {
        V3 offset = last - anchor;
        if (cached && std::max(std::abs(offset.x), std::abs(offset.y)) <= 1200.) {
            return false;
        }
        V3 p = last - origin;
        anchor = origin + V3{std::round(p.x / spacing), std::round(p.y / spacing), 0.} * spacing;
        cached = true;
        return true;
    }

    Display display(V3 velocity) const {
        V3 uv = (last - anchor) / range;
        double angle = std::atan2(track.x, track.y);
        Display out{
            {float(.5 + uv.x), float(.5 + uv.y), float(metresPerUnit / range), float(count)},
            {float(track.x), float(track.y), float(3.6 * std::hypot(velocity.x, velocity.y)),
             float((int(std::round(deg(angle))) + 360) % 360)},
            {}};
        V3 right{track.y, -track.x, 0.};
        float x = 0, y = 0;
        for (size_t i = 0; i < count; ++i) {
            V3 d = (path[i] - last) / metresPerUnit;
            float u = float(dot(right, d)), v = float(dot(track, d));
            out.trail[i] = {x, y, u, v};
            x = u;
            y = v;
        }
        return out;
    }
};
} // namespace fly
