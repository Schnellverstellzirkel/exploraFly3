#pragma once
#include "spatial_sound.hpp"
#include "space.hpp"
#include <cstdint>
#include <initializer_list>

namespace fly::acoustics {
// Eight stereo frames divide both the fixed 240 Hz tick and a 256-frame
// device buffer. Keep the control clock across arbitrary render boundaries.
constexpr int quantum = 8;
constexpr float controlRate = Sound::rate / quantum;

inline float limit(float x, float lo = 0, float hi = 1) {
    return std::isfinite(x) ? std::clamp(x, lo, hi) : std::clamp(0.f, lo, hi);
}

inline float square(float x) {
    return x * x;
}

inline float approach(float &value, float target, float seconds) {
    float next = value + (target - value) * (1.f / (1 + seconds * controlRate));
    // A sub-ulp update would strand a held rpm slightly off governor.
    value = next == value ? target : next;
    if (std::abs(value) < 1.e-18f) {
        value = 0.f;
    }
    return value;
}

using Pair = Stereo;

// One SplitMix64 draw supplies a pair of white excitations.
struct Noise {
    uint64_t counter{};

    Pair next() {
        uint64_t n = counter += 0x9e3779b97f4a7c15ULL;
        n = (n ^ (n >> 30)) * 0xbf58476d1ce4e5b9ULL;
        n = (n ^ (n >> 27)) * 0x94d049bb133111ebULL;
        n ^= n >> 31;
        return {int32_t(n) * 0x1p-31f, int32_t(n >> 32) * 0x1p-31f};
    }
};

// Trapezoidal state variable bandpass. The two integrator states persist
// when airspeed, the gust field or the listener moves the centre frequency.
struct Band {
    float g{}, k{}, scale{}, b{}, l{};

    void tune(float hz, float inverseQ) {
        float x = float(pi / Sound::rate) * hz;
        float xx = x * x;
        g = x * (1.f + xx * (1.f / 3 + xx * (2.f / 15 + xx * (17.f / 315))));
        k = g + inverseQ;
        scale = 1.f / (1.f + g * k);
    }

    float sample(float x) {
        float high = (x - k * b - l) * scale;
        float half = high * g;
        float band = b + half;
        b = band + half;
        l += (2 * g) * band;
        return band;
    }
};

// Fixed-point turns wrap without a phase reset, even after an hour of
// flight. Interpolate the top 32 bits of the running 64-bit accumulator.
constexpr uint32_t phase(double turns) {
    return uint32_t(int64_t(turns * 0x1p32));
}

struct Wave {
    static constexpr int bits = 9;
    static constexpr int size = 1 << bits;
    float table[size + 1]{};

    Wave(std::initializer_list<double> amplitudes) {
        for (int i = 0; i < size; ++i) {
            double theta = 2 * pi * i / size;
            double sum = 0;
            int order = 0;
            for (double amplitude : amplitudes) {
                sum += amplitude * std::sin(theta * ++order);
            }
            table[i] = float(sum);
        }
    }

    float operator()(uint32_t angle) const {
        constexpr int shift = 32 - bits;
        unsigned i = angle >> shift;
        float frac = float(angle & ((1u << shift) - 1)) * (1.f / (1u << shift));
        return table[i] + frac * (table[i + 1] - table[i]);
    }
};

inline const Wave sine{1};

struct PhaseOffset {
    uint32_t angle{}, change{};

    void target(float turns, bool cold) {
        auto desired = phase(turns);
        if (cold) {
            angle = desired;
        }
        // Difference modulo one turn, always take the shortest arc.
        change = uint32_t(int32_t(desired - angle) / quantum);
    }

    uint32_t next() {
        auto result = angle;
        angle += change;
        return result;
    }
};
} // namespace fly::acoustics
