#pragma once
#include "sound.hpp"
#include <algorithm>
#include <cmath>

namespace fly::acoustics {
inline constexpr float headRadius = .086f;

template <unsigned capacity> class History {
    static_assert((capacity & (capacity - 1)) == 0);
    static constexpr unsigned mask = capacity - 1;
    float ring[capacity]{};
    unsigned at{};

  public:
    void push(float x) { ring[++at & mask] = x; }

    float read(float delay) const {
        unsigned n = unsigned(delay), t = at - n;
        float a = ring[t & mask];
        return a + (delay - n) * (ring[(t - 1) & mask] - a);
    }
};

struct Stereo {
    float l{}, r{};
};

// Delay in samples measured from a common launch plane, broadband gain
// and the gain change above the head-shadow transition.
struct Tap {
    float delay, gain, high;
};

struct Head {
    Tap left, right;
};

// Finite-distance Woodworth geometry. Each visible ear sees a straight
// segment. After tangency, extend the ray along the surface of the head.
// Distances here are source-to-head-centre plus a signed correction.
inline Head image(SoundSource s, float nearest, float speed, float strength, bool glasses = false) {
    float q = headRadius / s.range;
    float tangent = std::asin(q);
    float lateral = std::asin(s.pan);
    float arc = std::sqrt(1.f - q * q);
    float offset = s.range - nearest + headRadius;
    auto ear = [&](float side) {
        float toward = side * s.pan;
        float correction;
        if (toward >= q) {
            float k = q - 2 * toward;
            correction = k / (1.f + std::sqrt(1.f + q * k));
        } else {
            correction = tangent - side * lateral - q / (1.f + arc);
        }
        float delay = (offset + headRadius * correction) * (Sound::rate / speed);
        // Keep the low orders audible around both sides of the head.
        // Attenuate high frequencies most strongly at the contralateral ear.
        // A glasses array retains the time cue with a smaller level
        // difference than in-ear microphones. Apply this to each source
        // before summing so two opposing arrivals keep their own timing.
        float sideGain = strength * toward * (glasses ? .735f : 1.f);
        float gain = strength + (.062f + q) * sideGain;
        float high = (toward < 0.f ? .76f : .22f) * sideGain;
        return Tap{std::clamp(delay, 0.f, 2046.f), gain, high};
    };
    return {ear(-1.f), ear(1.f)};
}

// A delay change from a hard camera cut must not sound like an aircraft
// accelerating past the head. Crossfade two reads from the same history
// on a cut. Smooth motion follows a single continuously moving read.
class Arrival {
    static constexpr unsigned blendFrames = 576;
    History<2048> pressureWave;
    unsigned fade{};
    Head goal{}, live{}, old{};
    Stereo low{};

    float pressure(Tap &tap, const Tap &target, const Tap &previous, float &filtered) {
        tap.delay += .0013f * (target.delay - tap.delay);
        tap.gain += .002f * (target.gain - tap.gain);
        tap.high += .002f * (target.high - tap.high);
        float x = pressureWave.read(tap.delay);
        float y = x * tap.gain;
        float upper = (x - filtered) * tap.high;
        if (fade) {
            float before = pressureWave.read(previous.delay);
            float weight = fade * (1.f / blendFrames);
            y += weight * (before * previous.gain - y);
            upper += weight * ((before - filtered) * previous.high - upper);
            x += weight * (before - x);
        }
        // Head-shadow transition near 2.1 kHz. See the 1 m sweeps in
        // research/sound/capture.md for the two lateral responses.
        filtered += .245f * (x - filtered);
        if (std::abs(filtered) < 1.e-18f) {
            filtered = 0;
        }
        return y + upper;
    }

  public:
    void aim(const Head &target, bool cold) {
        if (cold) {
            live = target;
            fade = 0;
        } else if (std::abs(goal.left.delay - target.left.delay) > 48.f ||
                   std::abs(goal.right.delay - target.right.delay) > 48.f) {
            if (fade) {
                return;
            }
            old = live;
            live = target;
            fade = blendFrames;
        }
        goal = target;
    }

    Stereo sample(float x) {
        pressureWave.push(x);
        float l = pressure(live.left, goal.left, old.left, low.l);
        float r = pressure(live.right, goal.right, old.right, low.r);
        fade -= fade != 0;
        return {l, r};
    }
};

// The canopy returns some of the first pressure front from each rail.
// Model two diffuse lateral returns, at the rail round-trip times with
// a signed ear offset. Both ears read one history of the incident field.
struct Enclosure {
    History<512> pressureWave;
    float field{};
    Stereo flight{}, goal{};
    float span{}, want{};

    void aim(float port, float starboard, float wing, float speed, bool cold) {
        // port and starboard are clamped to [.13,1.35] m. Even at
        // 290 m/s the longest return uses less than 462 samples.
        float samples = Sound::rate / speed;
        goal = {2 * samples * port, 2 * samples * starboard};
        want = headRadius * samples * wing;
        if (cold) {
            flight = goal;
            span = want;
        }
    }

    Stereo sample(Stereo x, float inside) {
        flight.l += .0013f * (goal.l - flight.l);
        flight.r += .0013f * (goal.r - flight.r);
        span += .0013f * (want - span);
        field += .17f * (.5f * (x.l + x.r) - field);
        if (std::abs(field) < 1.e-18f) {
            field = 0;
        }
        pressureWave.push(field);
        if (inside > 0) {
            float near = .123f + .058f * span / 14.f;
            float far = .246f - near;
            x.l += inside * (near * pressureWave.read(flight.l - span) +
                             far * pressureWave.read(flight.r + span) - .08f * x.l);
            x.r += inside * (far * pressureWave.read(flight.l + span) +
                             near * pressureWave.read(flight.r - span) - .08f * x.r);
        }
        return x;
    }
};
} // namespace fly::acoustics
