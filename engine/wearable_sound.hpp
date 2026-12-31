#pragma once
#include "acoustic_dsp.hpp"

namespace fly::acoustics {
// A model for the *output* of a wearable capture array. The directional
// part lives with the source paths in spatial_sound.hpp, before summation.
// Tune the electronics for the game's pressure range. They are separate
// from the airframe, and from the final overload guard on both outputs.
class WearableMic {
    struct Channel {
        float vent{}, coupling{}, body{}, top{};

        float sample(float x) {
            // Pressure equalisation at the capsule and AC coupling. Keep
            // the 67/80 Hz blade passages but reject deep common rumble.
            vent += .00730f * (x - vent); // 56 Hz
            x -= vent;
            coupling += .00340f * (x - coupling); // 26 Hz
            x -= coupling;
            // Small presence lift, followed by HF roll-off. No injected
            // noise floor, even at unpowered glide or on the ground.
            body += .132f * (x - body);
            top += .78f * (x + .19f * (x - body) - top);
            return top;
        }
    } left, right;

    float sum{}, energy{}, gain{1.f}, mix{};
    bool on{};

  public:
    void update(bool selected, bool cold) {
        if (cold || (selected && !on && mix == 0.f)) {
            left = right = {};
            energy = sum = 0.f;
            gain = 1.f;
            mix = cold && selected ? 1.f : 0.f;
        }
        on = selected;
        if (!on && mix == 0.f) {
            return;
        }
        // Mean stereo power from the *previous* eight samples. One gain
        // preserves lateral level and timing as the pilot looks around.
        approach(energy, sum * (.5f / quantum), .022f);
        sum = 0.f;
        // Approach 2:1 at high levels. The bounded 3.2 dB makeup gain
        // cannot turn a quiet engine or a pause into a bed of hiss.
        float target = 1.45f / std::sqrt(std::sqrt(1.f + 2000.f * energy));
        approach(gain, target, target < gain ? .034f : .45f);
    }

    Pair process(Pair x) {
        if (!on && mix == 0.f) {
            return x;
        }
        Pair mic{left.sample(x.l), right.sample(x.r)};
        sum += square(mic.l) + square(mic.r);
        // F4 is a listening change, never an aircraft reset.
        mix = std::clamp(mix + (on ? 1.f : -1.f) / 1440.f, 0.f, 1.f);
        return {x.l + mix * (gain * mic.l - x.l), x.r + mix * (gain * mic.r - x.r)};
    }
};

// Retain the output guard in both modes. This curve is exactly linear
// below its knee and has a continuous first derivative there.
inline float protect(float v) {
    float a = std::abs(v);
    if (a <= .82f) {
        return v;
    }
    float e = a - .82f;
    return std::copysign(.82f + .16f * (e / (.16f + e)), v);
}
} // namespace fly::acoustics
