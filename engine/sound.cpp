#include "sound.hpp"
#include "acoustic_dsp.hpp"
#include "piston_sound.hpp"
#include "rolling_gear.hpp"
#include "traveler_wing.hpp"
#include <type_traits>
#if defined(__x86_64__) && defined(__SSE2__)
#include <xmmintrin.h>
#endif
#include "camera.hpp"
#include "flight.hpp"
#include <cstdint>
#include <algorithm>
#include <cmath>

namespace fly {
SoundState soundOf(const Airframe &a, const Camera &listener, bool cockpit, double clearance,
                   bool overWater) noexcept {
    SoundState s;
    s.rpm = float(a.rpm);
    s.power = float(a.power);
    s.speed = float(a.speed);
    s.density = float(airDensity(a.location.z));
    s.induced = float(Python(a.speed, s.density).induced(a.power));
    s.soundSpeed = float(speedOfSound(a.location.z));
    s.alpha = float(a.alpha);
    s.slip = float(a.beta);
    s.load = float(a.load);
    s.roll = float(a.rates.y);
    s.separation = float(a.separation);
    s.brake = float(a.actuators.brake);
    s.cockpit = cockpit ? 1.f : 0.f;
    s.windEast = float(a.wind.x);
    s.windNorth = float(a.wind.y);
    s.windUp = float(a.wind.z);
    const V3 nose = a.pose * north;
    constexpr double hub = .5 * (wyvern::frontRotor + wyvern::rearRotor);
    const V3 toEngine = a.location - listener.eye + nose * hub;
    s.range = float(length(toEngine));
    const V3 direction = toEngine / std::max(.5f, s.range);
    s.pan = float(dot(direction, listener.axes.right));
    s.axial = float(-dot(direction, nose));
    const V3 right = a.pose * east;
    s.wingPan = float(dot(right, listener.axes.right));
    const V3 bearing = a.pose.inverse() * (-direction);
    s.azimuth = float(std::atan2(bearing.x, bearing.z) / (2 * pi));
    s.phase = float(a.rotorPhase / (2 * pi));
    const V3 toPipes =
        a.location - listener.eye + a.pose * V3{0, wyvern::pipeCenter.y, wyvern::pipeCenter.z};
    auto outlet = [&](double offset) {
        const V3 path = toPipes + right * offset;
        float range = float(length(path));
        return SoundSource{range, float(dot(path, listener.axes.right)) / std::max(.5f, range)};
    };
    s.port = outlet(-wyvern::pipeCenter.x);
    s.starboard = outlet(wyvern::pipeCenter.x);
    s.jetRear = float(dot(toPipes, nose) / std::max(.5, length(toPipes)));
    if (cockpit) {
        float lateral = float(dot(listener.eye - a.location, right));
        s.portWall += lateral;
        s.starboardWall -= lateral;
    }
    s.clearance = float(clearance);
    s.water = overWater ? 1.f : 0.f;
    return s;
}

namespace {
using namespace acoustics;

// Loading spectra at two representative effective blade Mach numbers.
// h * J_(4h)(4h M), normalized by the first order. The aft row sees a
// more impulsive load in the wake of the front row.
const Wave front{1, .403, .139, .045, .014, .004, .001};
const Wave aft{1, .564, .271, .122, .053, .023, .010, .004, .002, .001};
const Wave crossing{1, .38, .25, .143, .075, .05, .027, .018, .008};

// J4(4M) via its short alternating series over the subsonic range here.
// The argument squared avoids both a square root and runtime Bessel calls.
float radiation(float machSquared) {
    float x = 4 * machSquared;
    float a = 1 - x / 60;
    a = 1 - x * a / 45;
    a = 1 - x * a / 32;
    a = 1 - x * a / 21;
    a = 1 - x * a / 12;
    a = 1 - x * a / 5;
    return square(x) * a / (24.f * .05898842f);
}

struct Rotors {
    uint64_t turns{}, delta{};
    // Pitch changes alter how narrowly a blade meets the front row's wake.
    // The aft rotor and the two rows together share one shaft phase.
    float hub{}, third{}, fourth{}, packet{}, pressure{}, loadMean{};
    Band body, fastWake;
    Noise impulses{0x3f4545db12ULL};
    PhaseOffset frontPath, rearPath, wakeLag;
    float a{}, b{}, interaction{}, slow{}, rough{};
    float wash{}, tips{};
    Band turbulence, vortex;
    Noise loading{0x71d93f1ULL};
    Noise edges{0xb43afa19ULL};

    void update(const SoundState &s, bool cold) {
        constexpr float gap = float(wyvern::frontRotor - wyvern::rearRotor);
        constexpr float offset = float(4 * wyvern::rearOffset / (2 * pi));
        if (cold) {
            turns = uint64_t(phase(s.phase)) << 32;
        }
        delta = uint64_t(s.rpm * (0x1p64 / (60. * Sound::rate)));
        float shaft = s.rpm * (1.f / 60);
        float bpf = 4 * shaft;
        float rate = shaft * .05f;
        float axis = s.axial;
        float parallel = square(axis);
        float tangent = float(2 * pi * .8 * wyvern::propRadius) * shaft / s.soundSpeed;
        float disc = radiation(square(tangent) * (1 - parallel));
        float flow = std::max(28.f, s.speed + s.induced);
        float path = axis * bpf * (.5f * gap) / s.soundSpeed - 4 * s.azimuth;
        float travel = bpf * gap / flow;
        Pair noise = loading.next();
        float drift = limit(approach(slow, noise.l * 73, .29f), -1, 1);
        float eddy = limit(approach(rough, noise.r * 18, .016f), -1, 1);
        float jitter = .012f * drift + .004f * eddy;
        frontPath.target(path + jitter, cold);
        rearPath.target(offset + path - jitter, cold);
        // F(t - gap/U) - R(t) is a sum tone at eight times shaft speed.
        wakeLag.target(-offset - travel + 2 * jitter + .009f * eddy, cold);

        // A broad installation component remains near the hub axis. The
        // fourfold radiation mode peaks broadside, the interaction on axis.
        float density = std::sqrt(s.density * (1.f / 1.225f));
        float power = rate * rate * density * (.30f + .70f * s.power);
        float single = power * disc;
        // Track the flight load on two scales. Short pressure changes
        // brighten the encounter before the steady load reaches the hub.
        if (cold) {
            loadMean = s.power;
        }
        float attack = limit(5.f * (s.power - approach(loadMean, s.power, .24f)));
        float incidence = limit(2 * std::abs(s.slip) + 1.5f * std::abs(s.alpha));
        float boost = limit((s.speed - 152.f) / 60.f);
        float drive = limit(.88f * s.power + .49f * attack + .15f * incidence + .24f * boost);
        // Keep the passage tones mechanically exact. Load and turbulence
        // change their relative strengths and pressure at each encounter.
        float level = power * (1.f - .11f * s.cockpit);
        float strength = .46f + .22f * drive;
        a = .032f * single * (1 + .19f * drift) * strength;
        b = .017f * single * (1 - .12f * drift + .14f * eddy) * strength;
        hub = .026f * level * strength * (1.f - .18f * drift);
        interaction = .053f * level * (1.f + .18f * s.cockpit) * strength *
                      (.42f + .58f * parallel) * (1.f + .17f * eddy);
        float accent = level * (.6f + .4f * parallel);
        third = accent * (.005f + .027f * drive * drive) * (1.f + .23f * drift);
        fourth = accent * (.002f + .012f * drive * drive) * (1.f - .21f * drift);
        // Individual pressure packets in the blade wake.
        float intensity = level * (.024f + .060f * drive);
        packet = intensity * (1.f + .22f * drift + .12f * eddy);
        pressure = (.327f + .145f * drive) * power;
        fastWake.tune(325.f + 245.f * drive + .7f * s.speed, .65f);
        body.tune(49.f + .039f * s.speed, .52f);

        // Broadband wake encounter and blade self-noise. Frequency scales
        // with helical speed at the outer blade divided by local chord.
        float velocity = std::sqrt(square(float(2 * pi * wyvern::propRadius) * shaft) +
                                   square(s.speed + s.induced));
        float sweep = velocity / .20f;
        float mach = velocity / s.soundSpeed;
        float compressibility = float(ramp(.73, 1, mach));
        float broad = power * (1 + .14f * drift + .21f * incidence);
        wash = .23f * broad;
        tips = (.016f + .012f * compressibility) * broad;
        turbulence.tune(40 + .13f * sweep, .96f);
        vortex.tune(160 + .92f * sweep, .88f);
    }

    float sample() {
        uint32_t rotor = uint32_t(turns >> 32);
        turns += delta;
        uint32_t blade = rotor * 4;
        float f = front(blade + frontPath.next());
        uint32_t rear = rearPath.next();
        float r = aft(rear - blade);
        uint32_t encounter = wakeLag.next();
        float both = crossing(blade * 2 + encounter);
        // A = delayed front row, B = rear. The (1,1) phase above is
        // A-B. Reuse 2(A-B) and B to obtain (2,2) and (2,1) without
        // interpolating a second wake phase across every control step.
        uint32_t doubled = blade * 4 + encounter * 2;
        float drum = front(doubled + rear - blade);
        float bite = front(doubled + phase(.25));
        float pulse = hub * sine(blade) + a * f + b * r;
        float turn = sine(rotor);
        float tone = pulse * (1 + .11f * turn) +
                     (interaction * both + third * drum + fourth * bite) * (1 - .065f * turn);
        Pair excitation = impulses.next();
        float shudder = pressure * body.sample(excitation.l);
        float thump = packet * fastWake.sample(excitation.r) * (.92f + .19f * both + .07f * f);
        Pair e = edges.next();
        // Rotor-locked modulation keeps the broadband bursts tied to the
        // blade passage even on acceleration and during throttle transients.
        float rumble = wash * turbulence.sample(e.l) * (1 + .065f * f + .075f * r);
        float sweep = tips * vortex.sample(e.r) * (1 + .18f * both + .10f * f);
        return tone + rumble + sweep + thump + shudder;
    }
};

// The Python couples turbine, compressor and reduction gear. The 130 Hz
// shaft stays mechanically locked to the prop even at flight idle.
const Wave shaftWave{1, .42, .24, .085, .046, .022};
const Wave carrierWave{1, .31, .14, .045};

struct Machinery {
    uint64_t spindle{}, delta{}, carrier{}, gearDelta{};
    float casing{}, gearbox{}, whine{}, bearing{};
    Noise intake{0x5f43c9eaULL};
    Band compressor;

    void update(const SoundState &s) {
        double hz = s.rpm * (Python::reduction / 60.);
        delta = uint64_t(hz * (0x1p64 / Sound::rate));
        gearDelta = uint64_t(hz * ((2500. / 8000.) * 0x1p64 / Sound::rate));
        float rate = float(hz) / 130;
        float motion = rate * std::sqrt(s.density * (1.f / 1.225f));
        float load = .50f + .50f * s.power;
        float intakeGain = 1.f + .33f * s.axial;
        casing = .012f * motion * load * (1.f - .60f * s.cockpit);
        gearbox = .016f * motion * load * (1.f - .19f * s.cockpit);
        // The compressor has groups of 36 and 70 blades on the earlier
        // Python. Keep the high orders tucked into a wider intake band.
        float runup = 4 * rate * (1 - std::min(rate, 1.f));
        whine = motion * intakeGain * (.00093f + .0021f * runup);
        bearing = motion * intakeGain * (.0031f + .0022f * load + .007f * runup);
        compressor.tune(90 + 35 * float(hz), .42f);
    }

    float sample() {
        auto rotor = uint32_t(spindle >> 32);
        auto gear = uint32_t(carrier >> 32);
        spindle += delta;
        carrier += gearDelta;
        float drive = casing * shaftWave(rotor) + gearbox * carrierWave(gear);
        float high = sine(rotor * 36) + .28f * sine(rotor * 70);
        Pair n = intake.next();
        return drive + whine * high + bearing * compressor.sample(n.l);
    }
};

// Combustion follows heat release. The propeller governor can hold rpm
// while the energy in the residual jets changes considerably.
struct Exhaust {
    Noise fuel{0x3572e21aULL}, gas{0xef007127ULL};
    Band combustion, plumeL, plumeR, fineL, fineR;
    float heat{}, flame{}, large{}, fine{}, pulse{};

    void update(const SoundState &s, bool cold) {
        float speed = s.rpm * float(Python::reduction / 8000.);
        float ignition = float(ramp(1100, 1400, speed * 8000));
        float pressure = std::sqrt(s.density * (1.f / 1.225f)) * ignition;
        if (cold) {
            heat = s.power;
        }
        approach(heat, s.power, .18f);
        float surge = limit(s.power - heat, -.25f, .25f);
        float flicker = limit(approach(pulse, fuel.next().l * 26, .029f), -1, 1);
        // Static momentum estimate: residual thrust divided by the nominal
        // mass flow in kg/s. The jets leave above the wing roots.
        constexpr float deltaV = float(Python::jet / 23.8);
        float velocity = speed * (.40f + .60f * std::sqrt(heat));
        float flow = s.speed + deltaV * velocity;
        float scale = flow / float(2 * wyvern::pipeRadius);
        float aftGain = .72f + .28f * s.jetRear;
        float burn = pressure * speed * (.46f + .54f * heat + .38f * surge);
        float mix = pressure * square(square(velocity));
        // Opening the throttle brings out throat and exhaust ahead of
        // turbine speed. The governor otherwise masks the power change.
        float attack = limit(4.f * surge);
        flame = (.15f + .048f * heat) * burn * (1 + .18f * flicker + .67f * attack);
        large = .42f * mix * aftGain;
        fine = (.017f + .028f * attack) * mix * (.87f + .13f * s.jetRear);
        combustion.tune(160 + 152 * heat, 1.17f);
        plumeL.tune(25 + .18f * scale, .93f);
        plumeR.tune(25 + .18f * scale, .93f);
        fineL.tune(370 + 1.42f * scale, 1.35f);
        fineR.tune(370 + 1.42f * scale, 1.35f);
    }

    Pair sample() {
        Pair a = fuel.next(), b = gas.next(), c = gas.next();
        // A shared combustion signal feeds two outlets. Turbulent
        // mixing is local to each jet. Restore diffuse power after the
        // half-pressure split by sqrt(2), leaving coherent power alone.
        float core = flame * combustion.sample(a.l);
        float port = large * plumeL.sample(c.l) + fine * fineL.sample(b.l);
        float starboard = large * plumeR.sample(c.r) + fine * fineR.sample(b.r);
        return {core + 1.414214f * port, core + 1.414214f * starboard};
    }
};

struct Airflow {
    Band body, sideL, sideR, hissL, hissR, edgeL, edgeR;
    float low{}, mid{}, high{}, slow{}, fast{}, gust{}, shade{};
    float balance{}, edge{}, heldSpeed{}, surge{}, movement{};
    Noise weather{0xcad4b15331ULL};
    Noise excitation{0x4813b78162ULL};

    template <class Wing> void update(const SoundState &s, float windChange, bool cold) {
        float v = s.speed;
        float q = s.density * square(v) * (1.f / (1.225f * 10000));
        float pressure = std::sqrt(q);
        float angle = limit(s.alpha * 4.f, -.6f, .8f);
        Pair n = weather.next();
        float drift = limit(approach(slow, n.l * 73, .22f), -1, 1);
        float ripple = limit(approach(fast, n.r * 17, .013f), -1, 1);
        approach(gust, limit(windChange / 1.2f), .095f);
        float swell = 1 + .13f * drift + (.07f + .18f * gust) * ripple;
        // A rolling wing sees a local incidence change proportional to p*y/V.
        // Slip moves window turbulence to leeward. Project body left/right
        // onto the listener's ears, including when looking back at the tail.
        float roll = limit(s.roll * float(.4 * Wing::span) / std::max(v, 42.f), -.2f, .2f);
        float load = limit((std::abs(s.load) - 1.1f) * .28f);
        balance = limit(3.2f * roll - 2.3f * s.slip, -.46f, .46f) * s.wingPan;
        swell *= 1 + .14f * load + .09f * std::abs(balance);
        float scale = 1 + .10f * angle + .065f * drift;
        // Use the short wind-relative speed difference for acceleration,
        // plus independent side-slip and local gust cues. Stable cruise
        // carries only the slow roof pressure and a quiet lateral layer.
        if (cold) {
            heldSpeed = v;
        }
        approach(heldSpeed, v, .48f);
        float impulse = limit(std::abs(v - heldSpeed) / 24.f);
        float activity = limit(impulse + .68f * gust + .52f * load + .75f * std::abs(balance));
        approach(movement, activity, activity > movement ? .035f : .23f);
        surge = limit((v - 152.f) / 60.f);
        body.tune(51 + .19f * v, .91f);
        sideL.tune((161 + 1.57f * v) * scale, 1.10f);
        sideR.tune((174 + 1.63f * v) * scale, 1.10f);
        hissL.tune((491 + 6.10f * v) * scale, 1.26f);
        hissR.tune((535 + 6.38f * v) * scale, 1.26f);
        // Compress the extremes while retaining a strong dynamic pressure
        // dependence in the upper band and a gentler bass response.
        float rush = (1.9296f * q * q / ((.8f + q) * (.072f + q))) * swell;
        low = .205f * (1.43f * q / ((.1f + pressure) * (1 + .3f * pressure))) * swell *
              (1 + .38f * gust + .47f * movement + .28f * surge);
        mid = (.064f + .052f * movement) * rush;
        high = (.0046f + .017f * movement) * rush * (1 + .24f * angle);
        float speed = pressure * q;
        float flap = speed / (1 + speed) * s.brake;
        edge = (.15f * flap + rush * (.25f * std::abs(roll) + .017f * load));
        if (edge > 0) {
            edgeL.tune((194 + v * 3.8f) * (1 - .16f * balance), .62f);
            edgeR.tune((201 + v * 3.8f) * (1 + .16f * balance), .62f);
        }
    }

    Pair sample() {
        Pair a = excitation.next();
        Pair b = excitation.next();
        float pressure = body.sample((a.l + a.r) * .707107f);
        shade += .038f * (pressure - shade);
        float rumble = low * shade;
        float l = mid * sideL.sample(a.l) + high * hissL.sample(b.l);
        float r = mid * sideR.sample(a.r) + high * hissR.sample(b.r);
        if (edge > 0) {
            l += edge * edgeL.sample(b.l);
            r += edge * edgeR.sample(b.r);
        }
        return {rumble + l * (1 - balance), rumble + r * (1 + balance)};
    }
};

// Separate structure-borne resonance, airborne drive noise and two local
// boundary layers. Each ear retains independent pressure history. The
// cockpit attenuates upper orders more strongly than vibrations in the tub.
struct Ear {
    float drive{}, air{}, cabin{}, muffled{}, shake{}, frame{};

    float sample(float engine, float wind, float structure, float inside) {
        drive += .225f * (engine - drive);
        air += .120f * (wind - air);
        shake += .053f * (structure - shake);
        float exterior = .28f * engine + .72f * drive + .12f * wind + .88f * air + shake;
        cabin += .112f * (drive - cabin);
        muffled += .059f * (air - muffled);
        // Low-order pressure survives transmission through the airframe.
        // The airborne component reaches the pilot through the canopy.
        frame += .021f * (cabin - frame);
        float interior = .040f * engine + .19f * drive + .51f * cabin + .22f * frame + .11f * air +
                         .52f * muffled + .78f * shake;
        return exterior + inside * (interior - exterior);
    }
};

// Incipient stall is a broad shiver. Once the flow detaches, much larger
// vortices modulate the pressure on the airframe at a lower rate.
struct Buffet {
    Noise random{0xd6c93207ULL};
    Band wake, panel, flutter;
    float level{}, width{};

    template <class Wing> void update(const SoundState &s) {
        float effective = s.alpha - float(Wing::zero);
        float onset = float(effective >= 0 ? Wing::onset : Wing::inverted);
        float margin = std::abs(effective) / onset;
        float warning = float(ramp(.71, 1.03, margin));
        float detached = s.separation;
        float activity = .44f * warning + .56f * detached;
        if (activity <= 0) {
            level = 0;
            return;
        }
        float q = s.density * square(s.speed) * (1.f / (1.225f * 65 * 65));
        float projected = std::max(.18f, std::abs(std::sin(s.alpha)));
        constexpr float chord = float(Wing::area / Wing::span);
        float rate = limit(.17f * s.speed / (chord * projected), 4, 33);
        wake.tune(rate * quantum, 1.05f - .62f * detached);
        float pulse = wake.sample(random.next().l) * (38.f / std::sqrt(rate));
        float tremor = limit(pulse, -1, 1);
        level = activity * (1.4f * q / (.4f + q)) * (1 + .58f * tremor);
        width = .24f - .12f * detached;
        panel.tune(68.f - 18.f * detached, .62f);
        flutter.tune(240.f - 94.f * detached + .34f * s.speed, .85f);
    }

    Pair sample() {
        if (level == 0) {
            return {};
        }
        Pair e = random.next();
        float bass = .78f * panel.sample(e.l);
        float shake = width * flutter.sample(e.r);
        return {level * (bass + shake), level * (bass + .76f * shake)};
    }
};

// Short-delay (14–65 ms) ~1.8 kHz low-pass filtered outdoor terrain & cliff
// slapback reflection with asymmetric stereo valley-wall early-return taps
// and mild cross-valley rock bounce feedback.
struct CanyonReflection {
    History<4096> ring;
    float lpIn{}, lpL{}, lpR{};
    float delayL{1200.f}, delayR{1560.f};
    float targetL{1200.f}, targetR{1560.f};
    float wet{}, targetWet{}, fb{}, targetFb{};

    void update(const SoundState &s, bool cold) {
        float canyonMask = float(ramp(280., 18., double(s.clearance)));
        if (canyonMask <= 0.f) {
            targetWet = 0.f;
            targetFb = 0.f;
            if (cold) {
                wet = fb = 0.f;
            }
            return;
        }
        float h = std::clamp(s.clearance, 4.f, 260.f);
        float baseMs = std::clamp(14.f + .21f * h, 14.f, 52.f);
        float asym = limit(.34f * s.wingPan + .22f * std::tanh(s.roll * .5f), -.6f, .6f);
        float msToSamples = Sound::rate * .001f;
        targetL = std::clamp((baseMs * .88f + 4.0f * (1.f - asym)) * msToSamples, 672.f, 3120.f);
        targetR = std::clamp((baseMs * 1.12f + 4.8f * (1.f + asym)) * msToSamples, 672.f, 3120.f);
        float surface = 1.f + .26f * s.water;
        float cabinAtten = 1.f - .42f * s.cockpit;
        targetWet = .28f * canyonMask * surface * cabinAtten;
        targetFb = .22f * canyonMask;
        if (cold) {
            delayL = targetL;
            delayR = targetR;
            wet = targetWet;
            fb = targetFb;
        }
    }

    Pair sample(float radiated) {
        delayL += .0004f * (targetL - delayL);
        delayR += .0004f * (targetR - delayR);
        wet += .0008f * (targetWet - wet);
        fb += .0008f * (targetFb - fb);
        // Cascaded 1-pole LP at ~1.8 kHz (alpha = 1 - exp(-2*pi*1800/48000) = 0.210).
        float drive = radiated + fb * .5f * (lpL + lpR);
        lpIn += .210f * (drive - lpIn);
        if (std::abs(lpIn) < 1.e-18f) {
            lpIn = 0.f;
        }
        ring.push(lpIn);
        if (wet < 1.e-6f && std::abs(lpL) < 1.e-12f && std::abs(lpR) < 1.e-12f) {
            lpL = lpR = 0.f;
            return {};
        }
        float rawL = ring.read(delayL);
        float rawR = ring.read(delayR);
        lpL += .210f * (rawL - lpL);
        lpR += .210f * (rawR - lpR);
        if (std::abs(lpL) < 1.e-18f) {
            lpL = 0.f;
        }
        if (std::abs(lpR) < 1.e-18f) {
            lpR = 0.f;
        }
        return {wet * lpL, wet * lpR};
    }
};

// Below ~45 m AGL, rigid ground/water reflection reinforces sub-180 Hz bass
// and propeller slipstream bounce excites a rhythmic blade-passage belly thump.
struct GroundEffect {
    uint64_t washTurns{}, washDelta{};
    float lp1{}, lp2{};
    float bassGain{}, targetBass{};
    float thumpGain{}, targetThump{};
    Band washBand;
    Noise washNoise{0x91c3a54d2bULL};

    void update(const SoundState &s, bool direct, bool cold) {
        float ge = float(ramp(45., 2., double(s.clearance)));
        if (ge <= 0.f) {
            targetBass = 0.f;
            targetThump = 0.f;
            if (cold) {
                bassGain = thumpGain = 0.f;
            }
            return;
        }
        float surface = 1.f + .26f * s.water;
        float density = std::sqrt(s.density * (1.f / 1.225f));
        float rpmNorm = direct ? (s.rpm * float(1. / traveler::ratedRpm)) : (s.rpm * (1.f / 1200.f));
        float rpmScale = limit(rpmNorm, 0.f, 1.3f);
        float blades = direct ? 2.f : 4.f;
        double bpf = double(s.rpm) * double(blades) / 60.;
        washDelta = uint64_t(bpf * (0x1p64 / Sound::rate));
        if (cold) {
            washTurns = uint64_t(phase(double(s.phase) * double(blades))) << 32;
        }
        float powerDrive = .35f + .65f * s.power;
        targetBass = .24f * ge * surface;
        targetThump = .052f * ge * surface * density * rpmScale * rpmScale * powerDrive;
        washBand.tune(92.f + .28f * s.speed + 24.f * s.power, .78f);
        if (cold) {
            bassGain = targetBass;
            thumpGain = targetThump;
        }
    }

    struct Out {
        float bass{}, thump{};
    };

    Out sample(float radiated) {
        bassGain += .0012f * (targetBass - bassGain);
        thumpGain += .0012f * (targetThump - thumpGain);
        washTurns += washDelta;
        if (bassGain < 1.e-6f && thumpGain < 1.e-6f && std::abs(lp2) < 1.e-12f) {
            lp1 = lp2 = 0.f;
            return {};
        }
        // Cascaded 1-pole LPs at ~165 Hz (alpha = 0.0214 -> 12 dB/oct < 180 Hz).
        lp1 += .0214f * (radiated - lp1);
        lp2 += .0214f * (lp1 - lp2);
        if (std::abs(lp1) < 1.e-18f) {
            lp1 = 0.f;
        }
        if (std::abs(lp2) < 1.e-18f) {
            lp2 = 0.f;
        }
        float pulse = .64f + .36f * sine(uint32_t(washTurns >> 32));
        float wash = washBand.sample(washNoise.next().l);
        return {bassGain * lp2, thumpGain * wash * pulse};
    }
};

// High-G load and pre-stall buffet excite aluminum fuselage panel buzz
// and Perspex canopy rail flex creaks in cockpit view.
struct StructuralRattle {
    Band panelL, panelR, creak;
    Noise exciter{0x4a7f21e8c3ULL};
    uint64_t flutterPhase{}, flutterDelta{};
    float loadSlow{}, panelGain{}, targetPanel{}, creakGain{}, targetCreak{};

    template <class Wing> void update(const SoundState &s, bool cold) {
        if (cold) {
            loadSlow = s.load;
        }
        float loadDelta = std::abs(s.load - approach(loadSlow, s.load, .18f));
        float qGate = float(ramp(22., 65., double(s.speed)));
        float gStress = float(ramp(2.0, 5.2, std::abs(double(s.load))));
        float effective = s.alpha - float(Wing::zero);
        float onset = float(effective >= 0 ? Wing::onset : Wing::inverted);
        float margin = std::abs(effective) / onset;
        float stallStress = .45f * float(ramp(.72, 1.02, double(margin))) + .55f * s.separation;
        float stress = s.cockpit * qGate * limit(gStress + .85f * stallStress);
        if (stress <= 0.f) {
            targetPanel = targetCreak = 0.f;
            if (cold) {
                panelGain = creakGain = 0.f;
            }
            return;
        }
        float flutterHz = 16.f + 9.f * stress;
        flutterDelta = uint64_t(flutterHz * (0x1p64 / Sound::rate));
        panelL.tune(365.f + 55.f * stress, .28f);
        panelR.tune(418.f + 62.f * stress, .28f);
        creak.tune(940.f + 290.f * limit(loadDelta * 1.4f + .4f * stress), .20f);
        targetPanel = .34f * stress;
        targetCreak = .18f * stress * (.35f + .65f * limit(loadDelta * 1.1f + .40f * gStress));
        if (cold) {
            panelGain = targetPanel;
            creakGain = targetCreak;
        }
    }

    struct Out {
        Pair structure{};
        Pair cabinAir{};
    };

    Out sample() {
        panelGain += .0015f * (targetPanel - panelGain);
        creakGain += .0015f * (targetCreak - creakGain);
        flutterPhase += flutterDelta;
        if (panelGain < 1.e-6f && creakGain < 1.e-6f) {
            return {};
        }
        Pair n = exciter.next();
        float mod = .55f + .45f * sine(uint32_t(flutterPhase >> 32));
        float hitL = std::max(0.f, std::abs(n.l) - .35f) * std::copysign(1.f, n.l);
        float hitR = std::max(0.f, std::abs(n.r) - .35f) * std::copysign(1.f, n.r);
        float pL = panelGain * mod * panelL.sample(hitL);
        float pR = panelGain * mod * panelR.sample(hitR);
        float snap = std::max(0.f, std::abs(n.l * n.r) - .28f) * std::copysign(1.f, n.l);
        float c = creakGain * creak.sample(snap);
        return {{pL, pR}, {c * .90f, c * 1.10f}};
    }
};

// Cockpit/wearable MEMS microphone air-bleed low-frequency warmth and
// transparent stereo-linked C^1 soft-knee AGC + zero-clipping safety limiter.
struct WearableMic {
    Band bleedL, bleedR;
    Noise portNoise{0x6c8e91f31dULL};
    float bleedGain{}, targetBleed{};
    float env{};

    void update(const SoundState &s, float gustChange, bool cold) {
        if (s.cockpit <= 0.f || s.speed <= 15.f) {
            targetBleed = 0.f;
            if (cold) {
                bleedGain = 0.f;
            }
            return;
        }
        float q = s.density * square(s.speed) * (1.f / (1.225f * 125.f * 125.f));
        float aero = q / (.55f + q);
        float lateral = limit(std::abs(s.slip) * 4.f + gustChange * .55f);
        bleedL.tune(44.f + 22.f * aero + 12.f * lateral, .88f);
        bleedR.tune(49.f + 24.f * aero + 12.f * lateral, .88f);
        targetBleed = .0085f * s.cockpit * aero * (1.f + .85f * lateral);
        if (cold) {
            bleedGain = targetBleed;
        }
    }

    Pair process(Pair x, float inside) {
        bleedGain += .0012f * (targetBleed - bleedGain);
        if (bleedGain > 1.e-6f) {
            Pair n = portNoise.next();
            x.l += bleedGain * bleedL.sample(n.l);
            x.r += bleedGain * bleedR.sample(n.r);
        }
        float mag = std::max(std::abs(x.l), std::abs(x.r));
        float coeff = mag > env ? .0052f : .000189f;
        env += coeff * (mag - env);
        if (env < 1.e-18f) {
            env = 0.f;
        }
        float kneeStart = .36f - .12f * inside;
        float excess = std::max(0.f, env - kneeStart);
        float agc = 1.f / (1.f + excess * (1.15f + .65f * inside) * (excess / (excess + .14f)));
        auto softClip = [](float v) {
            float a = std::abs(v);
            if (a <= .82f) {
                return v;
            }
            float e = a - .82f;
            return std::copysign(.82f + .16f * (e / (.16f + e)), v);
        };
        return {softClip(x.l * agc), softClip(x.r * agc)};
    }
};
} // namespace

struct Sound::Mix {
    SoundState current{};
    Airflow wind;
    Buffet buffet;
    Rotors rotors;
    Machinery mechanics;
    Exhaust exhaust;
    PistonDrive piston;
    RollingGear gear;
    CanyonReflection canyon;
    GroundEffect ground;
    StructuralRattle rattle;
    WearableMic mic;
    Ear leftEar, rightEar;
    acoustics::Arrival nose, port, starboard;
    acoustics::Enclosure canopy;
    int left{};
    float volume{};
    bool cold{true};

    template <class Wing> void controls(const SoundState &s) {
        constexpr bool direct = std::is_same_v<Wing, Traveler>;
        auto track = [&](float &value, float target, float lag) {
            if (cold) {
                value = target;
            } else {
                approach(value, target, lag);
            }
        };
        track(current.rpm, limit(s.rpm, 0, direct ? 3500 : 1500), .014f);
        track(current.power, limit(s.power), .018f);
        track(current.axial, limit(s.axial, -1, 1), .035f);
        float bearing = limit(s.azimuth, -.5f, .5f) - current.azimuth;
        bearing -= .25f * std::floor(4 * bearing + .5f);
        track(current.azimuth, current.azimuth + bearing, .035f);
        current.azimuth -= .25f * std::floor(current.azimuth * 4 + .5f);
        track(current.jetRear, limit(s.jetRear, -1, 1), .035f);
        track(current.induced, limit(s.induced, 0, 60), .028f);
        track(current.soundSpeed, limit(s.soundSpeed, 290, 360), .09f);
        if (cold) {
            current.phase = limit(s.phase, -1, 1);
        }
        // Keep subsonic aero cues on their original velocity scale. The
        // fictional boost is represented by a transient, then a lower roar.
        float raw = limit(s.speed, 0, 1200);
        float excess = std::max(0.f, raw - 150.f);
        float soundSpeed = std::min(raw, 150.f) + excess / (1.f + excess / 76.f);
        track(current.speed, soundSpeed, .032f);
        track(current.cockpit, limit(s.cockpit), .09f);
        track(current.clearance, limit(s.clearance, 0.f, 500.f), .1f);
        track(current.water, limit(s.water), .12f);
        float proximity = 1.f / (1.f + square(current.clearance / 13.f));
        float scatter = 1.f + proximity * (.09f + .11f * current.water);
        auto source = [](SoundSource p) {
            return SoundSource{limit(p.range, .5f, 100), limit(p.pan, -1, 1)};
        };
        auto hub = source({s.range, s.pan});
        auto l = source(s.port), r = source(s.starboard);
        float nearest = std::min({hub.range, l.range, r.range});
        auto path = [&](SoundSource position, float attenuation, float level) {
            float gain = scatter * level / std::sqrt(1.f + square(position.range / attenuation));
            return acoustics::image(position, nearest, current.soundSpeed, gain);
        };
        nose.aim(path(hub, 32.f, 1.f), cold);
        port.aim(path(l, 24.f, .5f), cold);
        starboard.aim(path(r, 24.f, .5f), cold);
        track(current.density, limit(s.density, 0, 1.5f), .04f);
        track(current.alpha, limit(s.alpha, -1, 1), .024f);
        track(current.separation, limit(s.separation), .018f);
        track(current.load, limit(s.load, -8, 8), .025f);
        track(current.slip, limit(s.slip, -.3f, .3f), .028f);
        track(current.roll, limit(s.roll, -4, 4), .032f);
        track(current.wingPan, limit(s.wingPan, -1, 1), .03f);
        canopy.aim(limit(s.portWall, .13f, 1.35f), limit(s.starboardWall, .13f, 1.35f),
                   current.wingPan, current.soundSpeed, cold);
        track(current.brake, limit(s.brake), .024f);
        auto windDelta = [&](float &mean, float v) {
            v = limit(v, -100, 100);
            track(mean, v, .12f);
            return square(v - mean);
        };
        float variance = windDelta(current.windEast, s.windEast) +
                         windDelta(current.windNorth, s.windNorth) +
                         windDelta(current.windUp, s.windUp);
        float gustChange = std::sqrt(variance);
        bool seek = !cold && s.segment != current.segment;
        current.segment = s.segment;
        if (seek) {
            canyon = CanyonReflection{};
            ground = GroundEffect{};
            rattle = StructuralRattle{};
            mic = WearableMic{};
        }
        wind.update<Wing>(current, gustChange, cold);
        buffet.update<Wing>(current);
        canyon.update(current, cold || seek);
        ground.update(current, direct, cold || seek);
        rattle.update<Wing>(current, cold || seek);
        mic.update(current, gustChange, cold || seek);
        if constexpr (direct) {
            float groundSpeed = limit(s.groundSpeed, 0, 115);
            if (seek) {
                current.groundSpeed = groundSpeed;
                gear = RollingGear{};
            }
            track(current.groundSpeed, groundSpeed, .012f);
            piston.update(current, cold);
            gear.update(s, current, cold || seek);
        } else {
            rotors.update(current, cold);
            mechanics.update(current);
            exhaust.update(current, cold);
        }
        current.volume = limit(s.volume);
        cold = false;
    }

    template <class Wing> void block(float *out, int frames) {
        for (int i = 0; i < frames; ++i) {
            Pair stereo = wind.sample();
            Pair shake = buffet.sample();
            Pair engine, l, r;
            if constexpr (std::is_same_v<Wing, Traveler>) {
                auto p = piston.sample();
                auto wheels = gear.sample();
                engine = nose.sample(p.propeller);
                l = port.sample(p.induction);
                r = starboard.sample(p.exhaust);
                shake.l += p.vibration - p.side * current.wingPan + wheels.l;
                shake.r += p.vibration + p.side * current.wingPan + wheels.r;
            } else {
                engine = nose.sample(rotors.sample() + mechanics.sample());
                Pair jet = exhaust.sample();
                l = port.sample(jet.l);
                r = starboard.sample(jet.r);
            }
            float radiated = .5f * (engine.l + engine.r + l.l + l.r + r.l + r.r);
            Pair slap = canyon.sample(radiated);
            auto ge = ground.sample(radiated);
            auto stress = rattle.sample();
            shake.l += ge.thump + stress.structure.l;
            shake.r += ge.thump + stress.structure.r;
            auto source =
                canopy.sample({engine.l + l.l + r.l + ge.bass, engine.r + l.r + r.r + ge.bass},
                              current.cockpit);
            Pair heard{
                leftEar.sample(source.l + slap.l, stereo.l, shake.l, current.cockpit) +
                    current.cockpit * stress.cabinAir.l,
                rightEar.sample(source.r + slap.r, stereo.r, shake.r, current.cockpit) +
                    current.cockpit * stress.cabinAir.r};
            heard = mic.process(heard, current.cockpit);
            volume += std::clamp(current.volume - volume, -1.f / 512, 1.f / 1024);
            out[i * 2] = volume * heard.l;
            out[i * 2 + 1] = volume * heard.r;
        }
    }

    template <class Wing> void render(const SoundState &s, float *out, int frames) {
        while (frames > 0) {
            if (!left) {
                controls<Wing>(s);
                left = quantum;
            }
            int count = std::min(frames, left);
            block<Wing>(out, count);
            left -= count;
            out += 2 * count;
            frames -= count;
        }
    }
};

Sound::Sound(Powerplant engine) : mix(std::make_unique<Mix>()), plant(engine) {
}

Sound::~Sound() = default;

void Sound::render(const SoundState &s, float *out, int frames) noexcept {
#if defined(__x86_64__) && defined(__SSE2__)
    // Recursive filters can ring forever in the subnormal range.
    // Scope the policy to one mix call, including on the film thread.
    const unsigned before = _mm_getcsr();
    _mm_setcsr(before | _MM_FLUSH_ZERO_ON);
#endif
    if (plant == Powerplant::traveler) {
        mix->render<Traveler>(s, out, frames);
    } else {
        mix->render<Wyvern>(s, out, frames);
    }
#if defined(__x86_64__) && defined(__SSE2__)
    _mm_setcsr(before);
#endif
}
} // namespace fly
