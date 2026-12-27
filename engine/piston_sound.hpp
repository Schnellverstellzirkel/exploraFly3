#pragma once
#include "acoustic_dsp.hpp"
#include "traveler_disk.hpp"

namespace fly::acoustics {
// A single crank event, the derivative of t^3 (1-t)^(n+1).
// Zero area, value and slope at the join. Keep each event independent
// so a cylinder can change charge without splicing a running oscillator.
struct Pulse : Wave {
    explicit Pulse(unsigned n) : Wave({}) {
        float peak = 0;
        for (int i = 0; i < size; ++i) {
            double t = double(i) / size;
            table[i] = float(t * t * (3. - (n + 4.) * t) * std::pow(1. - t, n));
            peak = std::max(peak, table[i]);
        }
        for (auto &v : table) {
            v /= peak;
        }
    }
};

inline const Pulse burn{10}, valve{18}, breath{5}, tappet{51};
inline const Wave passage{1., .49, .19, .092, .047, .019, .008};

// A packet belongs to the riser it entered. Deposit it in the arrival
// buffer. A path change cannot retime the packet ahead of it, and two
// successive pulses can overlap at the junction.
class Manifold {
    static constexpr unsigned mask = 255;
    float arrivals[mask + 1]{};
    unsigned at{};
    History<256> reflected;
    float wall{}, loss{}, flight{}, target{};

  public:
    void tune(float speed, bool cold) {
        target = 2 * .64f * Sound::rate / speed;
        if (cold) {
            flight = target;
        }
    }

    float sample(float x, float delay) {
        auto a = unsigned(delay);
        float b = x * (delay - a);
        arrivals[(at + a) & mask] += x - b;
        arrivals[(at + a + 1) & mask] += b;
        float pressure = arrivals[at];
        arrivals[at] = 0;
        at = (at + 1) & mask;
        // A lossy round trip and a sign reversal at the tailpipe.
        flight += .0009f * (target - flight);
        loss += .18f * (reflected.read(flight) - loss);
        float throat = pressure - .56f * loss;
        wall += .23f * (throat - wall);
        reflected.push(wall);
        return .25f * pressure + .75f * wall;
    }
};

struct PistonDrive {
    struct Event {
        float energy{1}, delay{};
        uint32_t offset{};
    };

    Event shots[4]{};
    uint64_t turns{}, delta{};
    unsigned previous{4};
    Noise cycle{0x5de28fa3ULL}, flow{0xdc5d02d31ULL}, edges{0xf6c29fULL};
    Manifold pipes;
    Band cylinders, block, intake, pipe, blades, tips, turbulent, skirt, bearings;
    Band mounts, bulkhead, joint;
    float lateral{}, jetMix{};
    float heat{}, low{}, high{}, volume{}, air{}, drive{}, bladesGain{}, rush{}, gas{};
    float injection{}, clatter{}, rough{}, pulse{}, axial{};

    PistonDrive() {
        // Installation modes stay in Hz as excitation orders sweep through.
        block.tune(66.f, .53f);
        mounts.tune(43.f, .51f);
        bulkhead.tune(173.f, .62f);
        joint.tune(685.f, .72f);
        cylinders.tune(812.f, .52f);
        skirt.tune(1050.f, .56f);
        bearings.tune(2180.f, .98f);
        intake.tune(253.f, .77f);
    }

    void update(const SoundState &s, bool cold) {
        // A complete four-stroke cycle occupies two turns of the shaft.
        float rate = s.rpm * float(1. / traveler::ratedRpm);
        float charge = limit(s.power / std::max(.17f, rate));
        if (cold) {
            turns = uint64_t(phase(.5 * s.phase)) << 32;
            heat = charge;
        }
        delta = uint64_t(s.rpm * (0x1p64 / (120. * Sound::rate)));
        float surge = limit((charge - approach(heat, charge, .36f)) * 2.4f);
        Pair n = cycle.next();
        float drift = limit(approach(low, n.l * 73, .24f), -1, 1);
        float eddy = limit(approach(high, n.r * 18, .018f), -1, 1);
        float pressure = std::sqrt(s.density * (1.f / 1.225f));
        float burnRate = pressure * std::sqrt(rate) * limit((rate - .09f) * 9.f);
        volume = burnRate * (.42f + .56f * charge + .25f * surge) * (1 + .067f * drift);
        injection = (1.f - .19f * rate + .31f * charge) * (1.f + .053f * eddy);
        // Fixed-pitch blade loading and tip self-noise.
        float tip = float(2 * pi * traveler::shaft::radius / 60.) * s.rpm;
        float speed = std::sqrt(square(tip) + square(s.speed + s.induced));
        float wash = pressure * rate * rate * (.38f + .62f * charge);
        bladesGain = .049f * wash * (1 + .12f * drift);
        rush = wash * (.95f + .21f * eddy);
        axial = .5f * (1 + square(s.axial));
        drive = rate * pressure * (1.f + .14f * drift);
        air = (.071f + .068f * charge) * volume;
        clatter = .108f * rate * (.53f + .47f * charge);
        lateral = .025f * std::sqrt(rate) * (.5f + .50f * charge);
        jetMix = .71f * volume;
        rough = .49f * volume * (1 + .145f * eddy);
        pulse = .027f * volume * (1 + .3f * surge);
        gas = 440.f + 128.f * heat;
        pipes.tune(gas, cold);
        if (cold) {
            for (unsigned i = 0; i < 4; ++i) {
                ignite(i);
            }
        }
        pipe.tune(345.f + 83.f * heat, .83f);
        turbulent.tune(76.f + 42.f * rate, .72f);
        blades.tune(53.f + .91f * speed, .97f);
        tips.tune(158.f + 5.2f * speed, 1.12f);
    }

    void ignite(unsigned event) {
        // 1-3-2-4. Two risers on either side enter one transverse silencer.
        struct Path {
            float distance, strength;
        };

        constexpr Path firing[] = {{.71f, 1.04f}, {.50f, .94f}, {1.02f, .98f}, {.81f, 1.03f}};
        auto p = firing[event];
        auto change = edges.next();
        shots[event] = {p.strength * (1 + .095f * change.l),
                        (p.distance + .019f * change.r) * (Sound::rate / gas),
                        phase(-.039f + .011f * change.r)};
    }

    struct Output {
        float propeller, induction, exhaust, vibration, side;
    };

    Output sample() {
        auto cyclePhase = uint32_t(turns >> 32);
        turns += delta;
        auto event = cyclePhase >> 30;
        if (event != previous) {
            ignite(event);
            previous = event;
        }
        auto firing = cyclePhase * 4;
        auto vent = cyclePhase - phase(130. / 720.);
        auto draw = cyclePhase - phase(374. / 720.);
        auto p = shots[vent >> 30];
        float fire = burn(firing) * shots[event].energy;
        float release = valve(vent * 4) * p.energy;
        float suction = breath(draw * 4) * shots[draw >> 30].energy;
        Pair a = flow.next(), b = flow.next();
        float turn = sine(cyclePhase * 2);
        float blade = passage(firing + phase(.29));
        float prop = bladesGain * blade * (1 + .075f * turn) * axial;
        prop += rush * (.495f * blades.sample(b.l) + .056f * tips.sample(b.r)) * (1 + .16f * blade);
        float body = pulse * fire + rough * turbulent.sample(a.r) * (1 + .21f * fire);
        float caseVibration = .83f * block.sample(body) + .48f * body;
        // The valves seat just past the end of the exhaust stroke.
        // Each event excites short metal modes and their noisy tail.
        float seat = tappet(draw * 4 + shots[draw >> 30].offset);
        float strike = seat * (.49f + .42f * b.r) + .43f * a.l * (1 + fire);
        float scrape = .52f * a.r * (1 + .83f * release) - .34f * seat;
        float metal = cylinders.sample(strike) + .81f * skirt.sample(scrape);
        caseVibration += clatter * (metal + .57f * bearings.sample(b.l + seat));
        // Odd cylinders act on the right, even cylinders on the left.
        // Couple the common vertical mode and the first antisymmetric
        // motion of the mounting frame to the listener independently.
        float bank = event < 2 ? 1.f : -1.f;
        float swing = bank * (fire + .25f * a.l);
        float side = lateral * (mounts.sample(swing) + .63f * bulkhead.sample(swing)) +
                     .61f * clatter * joint.sample(bank * (.24f * fire + .34f * b.r));
        float throat = pipes.sample(release * injection * volume, p.delay);
        float outlet = .139f * throat + .081f * pipe.sample(throat + jetMix * b.r);
        float inlet = air * (.54f * suction + .62f * intake.sample(suction + .53f * a.l));
        return {prop + .015f * drive * turn, inlet, outlet, caseVibration, side};
    }
};
} // namespace fly::acoustics
