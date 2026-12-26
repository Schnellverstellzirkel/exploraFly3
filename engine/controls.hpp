#pragma once
#include "space.hpp"

namespace fly {
// Exact critically damped step for a held target. Frequency is the
// natural angular frequency in rad/s, not a per-frame lerp coefficient.
template <class T> struct Spring {
    T value{}, rate{};

    T approach(T target, double omega, double dt) {
        double g = std::exp(-omega * dt);
        T dx = value - target;
        T c = (rate + dx * omega) * dt;
        value = target + (dx + c) * g;
        rate = (rate - c * omega) * g;
        return value;
    }
};

// The stick is a disk. Apply the same transfer function to every
// direction with a soft onset, fine centre and calibrated outer ring.
inline V3 stick(double x, double y, double inner = .105, double outer = .97, double expo = .56) {
    inner = std::max(0., inner);
    double radius = std::sqrt(x * x + y * y);
    if (radius <= inner || outer <= inner) {
        return {};
    }
    expo = std::clamp(expo, 0., 1.);
    double t = std::min((radius - inner) / (outer - inner), 1.);
    double knee = std::min(t / .09, 1.);
    double r = t * ((1. - expo) + expo * t * t) * knee * (2 - knee);
    return V3{x, y, 0} * (r / radius);
}

struct Pilot {
    double pitch{}, roll{}, yaw{}, boost{}, brake{};
    bool cruise = true; // powered trim, turn off for free gliding
    bool level = false;
    bool surge = false; // hold for the fictional exploration drive
    bool agile = false; // live exploration controls, preserved in replays
};

struct Controls {
    static constexpr double stickFrequency = 48.;
    Spring<V3> stick;
    Spring<double> power, flaps;

    Pilot update(Pilot target, double dt) {
        auto limit = [](double x) { return std::clamp(x, -1., 1.); };
        V3 v = stick.approach({limit(target.pitch), limit(target.roll), limit(target.yaw)},
                              stickFrequency, dt);
        double b = flaps.approach(std::clamp(target.brake, 0., 1.), 26., dt);
        power.approach(std::clamp(target.boost, 0., 1.), 17., dt);
        // Glide trim requires an idle lever. A closing spring only
        // approaches zero, so seat it at the indicated idle detent.
        if (!target.cruise && target.boost <= 0. && power.value <= .01) {
            power = {};
        }
        return {v.x,          v.y,          v.z,         power.value * (1. - b), b, target.cruise,
                target.level, target.surge, target.agile};
    }
};
} // namespace fly
