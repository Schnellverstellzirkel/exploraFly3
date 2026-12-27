#pragma once
#include "acoustic_dsp.hpp"
#include <bit>

namespace fly::acoustics {
// A wheel remembers its own rim speed through a bounce. Audio time is
// independent of presentation rate. There is no scripted touchdown event.
class RollingGear {
    struct Wheel {
        float compression{}, rim{}, push{}, slip{}, travel{};
        float rolling{}, scrub{}, impact{}, pan{}, grip{}, speedNoise{};
        Band suspension, tread, drag, leg;
        Noise road;

        void update(float travelMetres, float speed, bool nose, float bearing, bool cold) {
            // Approximate normal force from a compliant strut and tyre.
            // At a seek or a cold start, a loaded tyre is already rolling.
            float weight = travelMetres * (nose ? 18.f : 22.f);
            if (cold) {
                compression = weight;
                rim = weight > 0 ? speed : 0;
            }
            float previous = compression;
            approach(compression, weight, .010f);
            // Finite impact energy at full deflection. A rest position
            // discontinuity cannot inject an arbitrarily large impulse.
            float closing = std::max(0.f, (compression - previous) * controlRate);
            float loading = .155f * closing / (4.9f + closing);
            float motion = compression / (1 + .26f * compression);
            // I/R² is the effective moving mass. Acceleration is bounded
            // by rolling friction capacity. Never step through zero slip.
            float initial = speed - rim;
            float maxStep = motion * ((nose ? 262.f : 358.f) / controlRate);
            rim += std::clamp(initial, -maxStep, maxStep);
            rim -= (1.f - limit(40.f * motion)) * rim * (1.f / (8.f * controlRate));
            if (rim < .0001f) {
                rim = 0;
            }
            float mismatch = limit(std::abs(initial) * (1.f / 33.f));
            float work = motion * mismatch;
            approach(slip, work, work > slip ? .003f : .024f);
            approach(push, loading, loading > push ? .0015f : .017f);
            approach(travel, motion * limit(rim * (1.f / 33.f)), .016f);
            float gain = nose ? .70f : 1.f;
            pan = bearing;
            // Velocity changes the encounter rate with surface roughness.
            // The gear-leg and cabin modes are fixed in the structure.
            rolling = .34f * gain * std::sqrt(travel);
            scrub = .19f * gain * std::sqrt(slip);
            grip = limit(11.f * slip) * (1.f - limit(1.83f * mismatch));
            impact = .71f * gain * push;
            suspension.tune(nose ? 74.f : 52.f, .34f);
            leg.tune(nose ? 1040.f : 885.f, .57f);
            tread.tune(57.f + 4.5f * rim, 1.14f);
            // Slip can pump a short mode. Varying patch stiffness
            // spreads it over neighbouring frequencies.
            float patch = limit(approach(speedNoise, road.next().l * 10.f, .003f), -1.f, 1.f);
            drag.tune((nose ? 1280.f : 911.f) + 166.f * motion - 57.f * mismatch + 94.f * patch,
                      .108f);
        }

        float sample() {
            Pair n = road.next();
            float pressure = impact * (1.72f * n.l + 1.65f);
            float chassis = suspension.sample(pressure + 1.95f * rolling * n.l);
            // Bounded negative damping through the partial-slip
            // region only. Dissipation wins at large excursions.
            float stick = drag.b * (.182f * grip) / (1 + 210.f * drag.b * drag.b);
            float friction = drag.sample(.30f * n.r * scrub + stick);
            float contact = tread.sample(n.l * rolling);
            float strain = leg.sample(n.r * (.51f * impact + .11f * rolling));
            return .90f * chassis + .76f * contact + friction + strain;
        }
    };

    Wheel wheels[3]{};
    unsigned active{};

  public:
    RollingGear() {
        for (unsigned j = 0; j < 3; ++j) {
            wheels[j].road.counter = 0xa39ba12c17ULL + 0xffddbe79ULL * j;
        }
    }

    void update(const SoundState &input, const SoundState &s, bool cold) {
        active = 0;
        for (unsigned j = 0; j < 3; ++j) {
            auto &w = wheels[j];
            float gap = limit(input.compression[j], 0, .09f);
            if (!gap && !w.rim && !w.compression && !w.push && !w.slip && !w.travel) {
                continue;
            }
            float bearing = (j == 0 ? -.38f : j == 1 ? .38f : 0.f) * s.wingPan;
            w.update(gap, s.groundSpeed, j == 2, bearing, cold);
            if (w.compression + w.push + w.slip + w.travel > 1.e-6f) {
                active |= 1u << j;
            }
        }
    }

    Pair sample() {
        Pair y;
        for (unsigned bits = active; bits; bits &= bits - 1) {
            auto &w = wheels[std::countr_zero(bits)];
            float p = w.sample();
            y.l += (1 - w.pan) * p;
            y.r += (1 + w.pan) * p;
        }
        return y;
    }
};
} // namespace fly::acoustics
