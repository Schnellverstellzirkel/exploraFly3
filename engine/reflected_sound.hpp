#pragma once
#include "acoustic_dsp.hpp"

namespace fly::acoustics {
// A single history of the outgoing pressure, before it encounters the
// listener's head or the cockpit. Up to three first arrivals per ear.
// The producer supplies the paths. No terrain access in the callback.
class Reflections {
    static constexpr unsigned capacity = 65536;
    History<capacity> pressure;
    unsigned valid{};
    float incident{};

    struct Path {
        float delay{}, goal{}, gain{}, target{}, pan{}, bearing{};
        float cutoff{};
        Pair low{};

        void aim(Echo e, float reference, float transmission, bool reset) {
            if (reset) {
                *this = {};
            }
            float next = limit(e.seconds, 0, 1.30f) * Sound::rate + reference;
            target = limit(e.strength) * transmission;
            if (target > 0) {
                if (gain < 1.e-5f) {
                    delay = next;
                    pan = limit(e.pan, -1, 1);
                    low = {};
                } else if (std::abs(next - goal) > .020f * Sound::rate) {
                    // New facet, camera cut or sudden occlusion. Let the
                    // old return die before moving the read head across
                    // unrelated samples. Never sweep a whole valley at once.
                    target = 0.f;
                    return;
                }
                goal = next;
                bearing = limit(e.pan, -1, 1);
                cutoff = .28f / (1 + 2.6f * limit(e.seconds, 0, 1.3f));
            }
        }

        void add(const History<capacity> &history, float available, float earTime, Pair &sum) {
            if (target == 0.f && gain < 1.e-5f) {
                return;
            }
            gain += (target - gain) * (target > 0 ? .0012f : .012f);
            delay += limit(.0011f * (goal - delay), -.72f, .72f);
            pan += .002f * (bearing - pan);
            float offset = pan * earTime;
            // Do not reach into samples left over from a previous segment.
            float fade = limit((available - delay - std::abs(offset) - 1.f) / 240.f);
            if (fade <= 0.f) {
                return;
            }
            low.l += cutoff * (history.read(std::max(0.f, delay + offset)) - low.l);
            low.r += cutoff * (history.read(std::max(0.f, delay - offset)) - low.r);
            sum.l += gain * fade * (1 - .23f * pan) * low.l;
            sum.r += gain * fade * (1 + .23f * pan) * low.r;
        }
    };
    Path paths[3];
    float earTime{};

  public:
    void aim(const SoundState &observation, float reference, float c, float inside, bool reset) {
        if (reset) {
            // Invalidate in O(1), including seeks on the audio thread.
            valid = 0;
            incident = 0;
        }
        earTime = headRadius * Sound::rate / c;
        // The direct path subtracts the nearest source's travel time.
        // Leave headroom for its ear offset, even just above the ground.
        reference = std::clamp(reference, 0.f, 2046.f) + earTime;
        for (int i = 0; i < 3; ++i) {
            paths[i].aim(observation.echoes[i], reference, 1.f - .48f * inside, reset);
        }
    }

    Pair sample(float emitted) {
        incident += .27f * (emitted - incident);
        pressure.push(incident);
        valid = std::min(capacity, valid + 1);
        Pair sum{};
        for (auto &path : paths) {
            path.add(pressure, float(valid), earTime, sum);
        }
        return sum;
    }
};
} // namespace fly::acoustics
