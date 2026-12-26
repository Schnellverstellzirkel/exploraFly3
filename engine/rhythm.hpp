#pragma once
#include "camera.hpp"
#include "rotation.hpp"
#include "timeline.hpp"

namespace fly {
// A replay checkpoint already contains the last input in Airframe::rates.
// Save the unsaturated state so a continuing turn remains bit-exact.
struct RigMemory {
    V3 lag{}, angle{};
};

// Causal stabilization for a body-mounted action camera. Filter the angular
// rates reported by the simulation. Camera pan and the aircraft pose stay
// independent. Once rates settle, the rigid camera correction decays to
// zero. The pilot may continue to hold a small offset in a sustained turn.
struct RigStabilizer {
    explicit constexpr RigStabilizer(V3 initialRates = {}) : previous(initialRates) {}

    constexpr RigStabilizer(V3 previousRates, RigMemory state)
        : previous(previousRates), lag(state.lag), angle(state.angle) {}

    constexpr RigMemory memory() const { return {lag, angle}; }

    static constexpr double limit = rad(.45);

    // Advance once per physics tick. For a predicted render pose, advance a
    // copy by the same fractional tick used to predict the aircraft rates.
    void advance(V3 rates, double dt = Timeline::step) {
        if (dt <= 0.) {
            return;
        }
        // Exact first-order hold in body coordinates
        //   lag'   = -slow * lag - rates'
        //   angle' = lag - fast * angle
        const double a = average(dt * slow);
        const double b = average(dt * fast);
        V3 change = rates - previous + lag * (dt * slow);
        angle += (lag - angle * fast) * (dt * b) + change * ((b - a) / (fast - slow));
        lag -= change * a;
        previous = rates;
    }

    V3 correction() const { return angle / std::sqrt(1. + norm2(angle) / (limit * limit)); }

    Camera apply(Camera camera, const Axes &body) const {
        rotate(camera.axes, spin(body.world(correction())));
        return camera;
    }

    static constexpr double headLimit = rad(1.5);

    // The existing filter states give the aircraft rate smoothed by both
    // poles, r / ((1 + s/slow)(1 + s/fast)), with no extra replay state.
    // A restrained counter-rotation damps quick changes without levelling
    // the horizon or delaying the pilot's deliberate look input.
    V3 filteredRates() const { return previous + lag + angle * slow; }

    V3 headTurn() const {
        constexpr double response = .24;
        const V3 rate = filteredRates();
        const V3 turn = rate * -response;
        // Reserve room for the change over one response interval. A cap
        // based only on speed repeatedly relaxes during a roll reversal,
        // which can leak pitch wobble into a smooth alternating turn.
        // The derivative of the doubly filtered rate is -slow*fast*angle.
        constexpr double k = response * response * slow * fast;
        const double demand = norm2(turn) + (k * k) * norm2(angle);
        return turn / std::sqrt(1. + demand / (headLimit * headLimit));
    }

    // The glasses follow the head about its anatomical pivot. Electronic
    // stabilization can change orientation only. Pan and tilt have already
    // placed the physical lens for this sample.
    Camera pilot(Camera camera, const Axes &body, Point pivot) const {
        const Rotation head = spin(body.world(headTurn()));
        const V3 arm = camera.eye - pivot;
        camera.eye += (head * arm) - arm;
        rotate(camera.axes, spin(body.world(correction())) * head);
        return camera;
    }

  private:
    // The slow state learns a deliberate turn. The fast state removes brief
    // perturbations. Both poles are design choices, independent of display Hz.
    static constexpr double slow = 1. / .32, fast = 1. / .024;
    V3 previous, lag{}, angle{};

    static constexpr void rotate(Axes &lens, Rotation q) {
        lens = {q * lens.right, q * lens.forward, q * lens.up};
    }

    static double average(double u) {
        // Mean of exp(-t) over one interval [0,u]. For a 240 Hz tick and
        // its fractions the degree-eight series has error below 4.1e-14.
        if (u > .18) {
            return -std::expm1(-u) / u;
        }
        return 1. + u * (-1. / 2 +
                         u * (1. / 6 +
                              u * (-1. / 24 +
                                   u * (1. / 120 +
                                        u * (-1. / 720 +
                                             u * (1. / 5040 + u * (-1. / 40320 + u / 362880)))))));
    }
};
} // namespace fly
