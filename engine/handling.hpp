#pragma once
#include "controls.hpp"
#include "timeline.hpp"
#include <array>

namespace fly {
// Call once per simulation tick. Each key supplies signed duty over this
// tick (pitch, roll, yaw). The existing aircraft spring handles centering.
class Handling {
    V3 held{}; // signed consecutive ticks per key pair, fractional at the edges

    // At 240 Hz spread only the extra pressure of sustained roll inputs.
    // Positive, unit-sum FIR taps reduce peak angular acceleration on a
    // reversal. See research/handling/filter.py for the constrained fit.
    struct Roll {
        static constexpr unsigned depth = 24;
        unsigned next{}, pending{};
        std::array<double, depth> history{};

        double shape(double command, double initial) {
            double extra = command - initial;
            if (extra == 0. && pending == 0) {
                return command;
            }
            const unsigned cursor = next < depth ? next : 0;
            auto lag = [&](unsigned ticks) {
                unsigned i = cursor >= ticks ? cursor - ticks : cursor + depth - ticks;
                return history[i] - extra;
            };
            double result = command + .14483 * lag(14) + .10794 * lag(18) + .16269 * lag(24);
            history[cursor] = extra;
            next = cursor + 1;
            pending = extra != 0. ? depth : pending - 1;
            return result;
        }
    } roll;

    template <int milliseconds>
    static double axis(double &ticks, double key, double analog, double start, bool assisted) {
        if (key == 0.) {
            ticks = 0.;
            return analog;
        }
        constexpr double rise = Timeline::hz * (milliseconds * .001);
        const double duty = std::min(std::abs(key), 1.);
        const double from = key * ticks > 0. ? std::abs(ticks) : 0.;
        const double active = std::min(duty, rise - from);
        const double to = from + active;
        ticks = std::copysign(assisted ? to : rise, key);
        double command = duty;
        if (assisted && from < rise) {
            // Integrate the cubic smoothstep's deficit from full travel.
            // Partitioning a press across tick edges preserves its impulse.
            const double half = active * (.5 / rise);
            const double m = 1. - from / rise - half;
            const double deficit = m * m * (3. - 2. * m) + half * half * (1. - 2. * m);
            command -= (1. - start) * active * deficit;
        }
        return std::copysign(command, key) + (1. - duty) * analog;
    }

  public:
    void reset() { *this = {}; }

    Pilot update(V3 keyboard, Pilot analog, bool assisted = true) {
        analog.pitch = axis<500>(held.x, keyboard.x, analog.pitch, .12, assisted);
        constexpr double initial = .15;
        double key = std::clamp(keyboard.y, -1., 1.);
        double demand = axis<450>(held.y, key, analog.roll, initial, assisted);
        if (assisted && (analog.roll == 0. || std::abs(key) == 1.)) {
            demand = roll.shape(demand, initial * key);
        } else if (roll.pending) {
            roll = {}; // direct command or analogue takeover
        }
        analog.roll = demand;
        analog.yaw = axis<400>(held.z, keyboard.z, analog.yaw, .18, assisted);
        return analog;
    }
};
} // namespace fly
