#include "sound.hpp"
#include "spatial_sound.hpp"
#include "reflected_sound.hpp"
#include "terrain_sound.hpp"
#include "wearable_sound.hpp"
#include "flight.hpp"
#include "camera.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <cstdlib>
#include <vector>

using namespace fly;

namespace {
constexpr int rate = Sound::rate;
using Samples = std::vector<float>;

double square(double x) {
    return x * x;
}

double db(double energy) {
    return 10 * std::log10(energy + 1.e-30);
}

Samples clip(SoundState s, int seconds = 2) {
    Samples output(seconds * 2 * rate);
    Sound sound;
    sound.render(s, output.data(), rate);
    sound.render(s, output.data(), rate * seconds);
    return output;
}

struct Stats {
    double rms{}, high{}, balance{}, coherence{}, peak{}, dc{};

    explicit Stats(const Samples &x) {
        double ll = 0, rr = 0, lr = 0, last = 0;
        for (size_t i = 0; i < x.size(); i += 2) {
            double l = x[i], r = x[i + 1];
            if (!std::isfinite(l + r)) {
                std::fprintf(stderr, "Nonfinite audio at frame %zu\n", i / 2);
                std::abort();
            }
            peak = std::max({peak, std::abs(l), std::abs(r)});
            ll += l * l;
            rr += r * r;
            lr += l * r;
            dc += l + r;
            high += square(l - last);
            last = l;
        }
        rms = db((ll + rr) / x.size());
        high = db(2 * high / x.size());
        balance = db(rr) - db(ll);
        coherence = lr / std::sqrt(ll * rr + 1.e-40);
        dc /= x.size();
    }
};

// Project onto a physical order at its exact fractional frequency.
double tone(const Samples &x, double hz) {
    double phase = 2 * std::numbers::pi * hz / rate;
    double c = std::cos(phase), s = std::sin(phase);
    double a = 1, b = 0, real = 0, imaginary = 0;
    for (size_t i = 0; i < x.size(); i += 2) {
        double sample = x[i] + x[i + 1];
        real += a * sample;
        imaginary += b * sample;
        double next = a * c - b * s;
        b = a * s + b * c;
        a = next;
    }
    return db(2 * (square(real) + square(imaginary)) / square(double(x.size())));
}

bool gear() {
    Sound mix(Powerplant::traveler);
    SoundState s{.cockpit = 1.f, .groundSpeed = 35};
    Samples pressure(rate);
    mix.render(s, pressure.data(), rate / 2);
    if (Stats(pressure).peak > 0) {
        return false;
    }
    s.compression[0] = .045f;
    mix.render(s, pressure.data(), rate / 2);
    Stats touchdown(pressure);
    // Closed throttle and stationary air keep the other paths silent.
    // Spin fully up, let go, then bounce back on the same wheel.
    s.compression[0] = 0;
    mix.render(s, pressure.data(), rate / 2);
    s.compression[0] = .045f;
    mix.render(s, pressure.data(), rate / 2);
    Stats bounce(pressure);
    s.groundSpeed = 0;
    ++s.segment;
    mix.render(s, pressure.data(), rate / 2);
    mix.render(s, pressure.data(), rate / 2);
    double rest = Stats(pressure).peak;
    double peak = 0;
    s.groundSpeed = 110;
    Samples tick(400);
    for (int i = 0; i < 720; ++i) {
        auto z = .09f * std::abs(std::sin(i * .675f));
        s.compression.fill(i < 120 ? .09f : z);
        mix.render(s, tick.data(), 200);
        peak = std::max(peak, Stats(tick).peak);
    }
    std::printf(
        "Tyres · left main R−L %+.1f dB · high band on bounce %+.1f dB · rest %.3g · stress %.3f\n",
        touchdown.balance, bounce.high - touchdown.high, rest, peak);
    return touchdown.balance < -3 && bounce.high < touchdown.high - 1 && rest < 1.e-6 && peak < .9;
}

bool directDrive() {
    auto piston = [](float rpm, float power) {
        SoundState s{.rpm = rpm, .power = power, .speed = 43.2f, .cockpit = 1.f};
        s.range = 2.3f;
        s.port.range = 2.1f;
        s.starboard.range = 1.8f;
        Sound mix(Powerplant::traveler);
        Samples x(rate * 4);
        mix.render(s, x.data(), rate);
        mix.render(s, x.data(), 2 * rate);
        return x;
    };
    auto approach = piston(2020, .26f);
    auto fast = piston(2650, .86f);
    auto loaded = piston(2020, .72f);
    auto cut = piston(0, 0);
    constexpr double order = 2020. / 30;
    double near = tone(approach, order);
    double shift = tone(fast, 2650. / 30) - tone(fast, order);
    double pull = Stats(loaded).rms - Stats(approach).rms;
    std::printf("O-320 · %.3f Hz %.1f dBFS · climb shift %+.1f dB · load %+.1f dB\n", order, near,
                shift, pull);
    return near > -54 && near > tone(cut, order) + 22 && near > tone(approach, 1500. / 30) + 12 &&
           shift > 19 && pull > 2.5 && Stats(fast).peak < .9 && std::abs(Stats(approach).dc) < .001;
}

bool pressure() {
    Stats calm(clip({})), slow(clip({.speed = 30})), fast(clip({.speed = 60}));
    Stats cruise(clip({.speed = 125})), thin(clip({.speed = 125, .density = .6f}));
    double delta = fast.rms - slow.rms, air = fast.high - slow.high;
    std::printf("Airflow · 30→60 m/s %+.1f dB (%+.1f high) · 125 m/s %.1f dBFS · "
                "L/R r %.2f · thin air %+.1f dB\n",
                delta, air, cruise.rms, cruise.coherence, thin.rms - cruise.rms);
    return calm.peak == 0 && delta > 5 && delta < 10 && air > delta + 4 && cruise.rms > fast.rms &&
           cruise.rms < -20 && std::abs(cruise.balance) < 1 && cruise.coherence > .15 &&
           cruise.coherence < .85 && thin.rms < cruise.rms - 1;
}

bool buffet() {
    Stats attached(clip({.speed = 65})), warning(clip({.speed = 65, .alpha = .23f}));
    Stats separated(clip({.speed = 65, .alpha = .45f, .separation = 1}));
    Stats inverted(clip({.speed = 65, .alpha = -.30f}));
    std::printf("Buffet · 65 m/s attached/pre-stall/separated %.1f %.1f %.1f dBFS · "
                "inverted onset %+.1f dB\n",
                attached.rms, warning.rms, separated.rms, inverted.rms - attached.rms);
    return warning.rms > attached.rms + 2 && separated.rms > warning.rms + 2 &&
           separated.high - attached.high < separated.rms - attached.rms &&
           inverted.rms > attached.rms + 1;
}

bool bank() {
    Stats right(clip({.speed = 125, .roll = 1.68f})), left(clip({.speed = 125, .roll = -1.68f}));
    Stats aft(clip({.speed = 125, .roll = 1.68f, .wingPan = -1}));
    Stats leeward(clip({.speed = 125, .slip = .11f}));
    Stats straight(clip({.speed = 125})), brake(clip({.speed = 125, .brake = 1}));
    std::printf("Bank · R−L %+.1f/%+.1f dB rolling right/left · aft %+.1f dB · "
                "slip %+.1f dB · brake %+.1f dB\n",
                right.balance, left.balance, aft.balance, leeward.balance,
                brake.rms - straight.rms);
    return right.balance > 1 && left.balance < -1 && aft.balance < -1 && leeward.balance < -1 &&
           brake.rms > straight.rms + 1;
}

bool propellers() {
    SoundState s{.rpm = 1200, .power = .75f, .speed = 125, .induced = 3.4f};
    auto axis = clip(s);
    s.axial = 0;
    auto broadside = clip(s);
    s.rpm = float(8000. / 6.5);
    s.power = 1;
    auto takeoff = clip(s);
    double bpf = double(s.rpm) / 15;
    double axial = tone(axis, 160) - tone(axis, 80);
    double disc = tone(broadside, 80) - tone(broadside, 160);
    double shift = tone(takeoff, bpf) - tone(takeoff, 80);
    std::printf("Rotors · 80/160 Hz broadside %+.1f dB · 160/80 Hz on axis %+.1f dB · "
                "%.3f/80 Hz takeoff %+.1f dB\n",
                disc, axial, bpf, shift);
    return axial > 4 && disc > 4 && shift > 15 && tone(axis, 320) > tone(axis, 340) + 10;
}

// Both samples have a governed 1200 rpm propeller. A throttle pull must
// redistribute energy between the mixed orders even at constant speed.
bool loading() {
    SoundState s{.rpm = 1200, .power = .16f, .speed = 125, .induced = 1.1f, .cockpit = 1};
    auto low = clip(s);
    s.power = .92f;
    s.induced = 4;
    auto high = clip(s);
    double change = tone(high, 240) - tone(low, 240);
    double colour = change - (tone(high, 160) - tone(low, 160));
    double drive = Stats(high).rms - Stats(low).rms;
    std::printf("Load · 16→92%% at cruise rpm %+.1f dB · 240 Hz %+.1f dB · 240/160 Hz %+.1f dB\n",
                drive, change, colour);
    return drive > 4 && drive < 14 && colour > 3 && tone(high, 240) > tone(high, 242) + 10;
}

bool machinery() {
    auto cruise = clip({.rpm = 1200, .power = .67f, .axial = 1});
    double shaft = tone(cruise, 130), first = tone(cruise, 4680), last = tone(cruise, 9100);
    std::printf("Python · shaft 130 Hz %.1f dBFS · compressor 4680/9100 Hz %.1f %.1f dBFS\n",
                shaft, first, last);
    return shaft > tone(cruise, 131) + 10 && first < shaft - 10 && first > -72 &&
           last < first - 4 && last > -83;
}

// Compare the fractional arrival times against independent source-to-ear
// distances. The far ear's shortest path wraps around a rigid sphere.
bool head() {
    using namespace acoustics;
    constexpr double radius = .086;
    double worst = 0;
    for (float distance : {.51f, 1.f, 2.5f, 7.f, 90.f}) {
        for (int j = -1000; j <= 1000; j++) {
            float pan = j * .001f;
            auto path = image({distance, pan}, distance, 330, 1);
            auto direct = [&](double cosine) {
                double d = distance, theta = std::acos(cosine), limit = std::acos(radius / d);
                if (theta > limit) {
                    return std::sqrt(d * d - radius * radius) + radius * (theta - limit);
                }
                return std::sqrt(d * d + radius * radius - 2 * d * radius * cosine);
            };
            auto error = [&](Tap ear, double cosine) {
                return std::abs((direct(cosine) - distance + radius) * rate / 330 - ear.delay);
            };
            if (pan * (path.left.delay - path.right.delay) < 0 ||
                pan * (path.left.high - path.right.high) > 0) {
                return false;
            }
            worst = std::max({worst, error(path.left, -pan), error(path.right, pan)});
        }
    }
    std::printf("Head · 20,010 ear paths · peak error %.6f sample\n", worst);
    return worst < .00004;
}

bool outlets() {
    Airframe a{};
    Camera c{a.location + wyvern::eye, a.pose.axes()};
    auto front = soundOf(a, c, true, 200, false);
    c.axes = attitude(rad(90)).axes();
    auto side = soundOf(a, c, true, 200, false);
    c.eye += east * .12;
    auto lean = soundOf(a, c, true, 200, false);
    std::printf("Head turn · front outlets %+.2f/%+.2f · facing right, hub %+.2f outlets "
                "%+.2f/%+.2f\n",
                front.port.pan, front.starboard.pan, side.pan, side.port.pan, side.starboard.pan);
    return front.port.pan < -.3f && front.starboard.pan > .3f &&
           front.port.range == front.starboard.range && side.pan < -.8f && side.port.pan > .3f &&
           side.starboard.pan > .3f && lean.port.range > lean.starboard.range;
}

bool arrayCapture() {
    using namespace acoustics;
    // Both ears must still receive the same wavefront at the physical
    // time. Test lateral level contrast through the actual moving filter.
    auto lateral = [](bool glasses, double hz) {
        Arrival ray;
        auto taps = image({1, 1}, 1, 340, 1, glasses);
        ray.aim(taps, true);
        Samples x(rate);
        for (int i = 0; i < rate; ++i) {
            Pair y = ray.sample(float(std::sin(i * 2 * pi * hz / rate)));
            if (i >= rate / 2) {
                x[2 * i - rate] = y.l;
                x[2 * i - rate + 1] = y.r;
            }
        }
        return Stats(x).balance;
    };
    auto ears = image({1, 1}, 1, 340, 1);
    auto mics = image({1, 1}, 1, 340, 1, true);
    double dry = lateral(false, 4000), recorded = lateral(true, 4000);
    double low = lateral(true, 500);
    std::printf("Lateral 1 m · 4 kHz ears %.2f / array %.2f dB · array 500 Hz %.2f dB\n",
                dry, recorded, low);
    return ears.left.delay == mics.left.delay && ears.right.delay == mics.right.delay &&
           dry > 9 && dry < 13 && recorded > 7 && recorded < dry - 1.5 && low > 1 && low < 3.5;
}

bool captureSwitch() {
    SoundState s{.rpm = 1200, .power = .5f, .speed = 125, .cockpit = 1};
    Sound untouched, switched;
    Samples a(rate), b(rate);
    double difference = 0, edge = 0, previous = 0;
    for (int i = 0; i < 5; ++i) {
        s.glasses = false;
        untouched.render(s, a.data(), rate / 2);
        s.glasses = i == 1 || i == 2;
        switched.render(s, b.data(), rate / 2);
        if (i == 0 && a != b) {
            return false;
        }
        if (i == 2) {
            for (size_t j = 0; j < a.size(); ++j) {
                difference += square(a[j] - b[j]);
            }
        }
        if (i == 1 || i == 3) {
            edge = std::max(edge, std::abs(b.front() - previous));
        }
        previous = b[b.size() - 2];
    }
    // The F4 path and fade have gone away. No change of generator phase
    // or of cabin excitation is permitted to survive the switch.
    double residual = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        residual = std::max(residual, std::abs(double(b[i]) - a[i]));
    }
    std::printf("F4 · capture difference %.1f dBFS · restored dry peak %.4g\n",
                db(difference / a.size()), residual);
    return db(difference / a.size()) > -54 && residual < .00001 && edge < .01 &&
           Stats(clip({.glasses = true})).peak == 0;
}

bool electronics() {
    auto measure = [](float level, int hz) {
        acoustics::WearableMic mic;
        double energy = 0;
        for (int i = 0; i < 2 * rate; ++i) {
            if (i % acoustics::quantum == 0) {
                mic.update(true, i == 0);
            }
            float x = level * float(std::sin(i * 2 * pi * hz / rate));
            auto y = mic.process({x, .5f * x});
            if (y.r != .5f * y.l) {
                return -1000.;
            }
            if (i >= rate) {
                energy += square(y.l);
            }
        }
        return db(energy / rate);
    };
    double reference = measure(.012f, 160);
    double drive = measure(.12f, 160) - reference;
    double vent = measure(.012f, 40) - reference;
    std::printf("Array · +20 dB drive gives %+.2f dB · 40 vs 160 Hz %+.2f dB\n", drive, vent);
    return drive > 12 && drive < 18 && vent > -8 && vent < -4;
}

bool terrain() {
    // A flat sea and a 2.5:1 bank on just one side of the same track.
    // Solve the reflected flight time independently by fixed point.
    auto profile = [](bool bank, V3 ear, double velocity) {
        acoustics::ImageSource prop({0, 0, 20}, {0, -5, 20}, ear, north * velocity, 340);
        SoundState s;
        prop.landscape(s, [=](Point p) { return bank ? std::max(0., 2.5 * (p.x - 24)) : 0.; });
        return s.echoes;
    };
    auto sea = profile(false, east, 100);
    auto cut = profile(true, east, 100);
    auto aft = profile(true, -east, 100);
    auto boost = profile(true, east, 1000);
    double flight = 0;
    for (int i = 0; i < 32; ++i) {
        flight = std::hypot(5. - flight * 100., 40.) / 340.;
    }
    double error = std::abs(sea[0].seconds - (flight - 5. / 440.)) * rate;
    std::printf("Terrain · moving image error %.5f sample · bank pan %+.3f · aft %+.3f\n",
                error, cut[2].pan, aft[2].pan);
    return error < .001 && sea[0].strength > .05f && !sea[1].strength && !sea[2].strength &&
           !cut[1].strength && cut[2].strength > .02f && cut[2].pan > .8f &&
           cut[2].pan == -aft[2].pan && cut[2].seconds == aft[2].seconds &&
           !boost[0].strength && !boost[2].strength;
}

bool returns() {
    // A single short pulse at the source. When turning to face the
    // opposite side of the valley, it must reach the other ear first.
    auto impulse = [](float pan, bool seek) {
        acoustics::Reflections reflection;
        SoundState s;
        s.echoes[0] = {.1f, .5f, pan};
        std::array<int, 2> first{-1, -1};
        for (int i = -6000; i < 6000; ++i) {
            if (i % acoustics::quantum == 0) {
                reflection.aim(s, 0, 344, 0, i == -6000 || (seek && i == 800));
            }
            auto y = reflection.sample(i == 0 ? 1.f : 0.f);
            if (first[0] == -1 && std::abs(y.l) > 1.e-6f) {
                first[0] = i;
            }
            if (first[1] == -1 && std::abs(y.r) > 1.e-6f) {
                first[1] = i;
            }
        }
        return first;
    };
    auto right = impulse(1, false), left = impulse(-1, false), reset = impulse(1, true);
    std::printf("Reflected pulse · right %d/%d · left %d/%d · after seek %d/%d\n", right[0],
                right[1], left[0], left[1], reset[0], reset[1]);
    return right[1] == 4800 && right[0] == 4824 && left[0] == right[1] && left[1] == right[0] &&
           reset[0] == -1 && reset[1] == -1;
}

bool rail() {
    // At fixed dynamic pressure, a changing load can release a stuck
    // joint. Holding it must leave only pressure-driven panel motion.
    Sound mix;
    SoundState s{.speed = 125, .load = 1, .cockpit = 1};
    Samples x(2 * rate / 5);
    auto fifth = [&]() {
        mix.render(s, x.data(), rate / 5);
        return Stats(x);
    };
    for (int i = 0; i < 5; ++i) {
        fifth();
    }
    s.load = 5.f;
    auto onset = fifth();
    for (int i = 0; i < 5; ++i) {
        fifth();
    }
    auto steady = fifth();
    std::printf("Canopy · upper band on pulling to 5 g vs holding %+.1f dB\n",
                onset.high - steady.high);
    return onset.high > steady.high + 3 && onset.peak < .3;
}

bool cut() {
    using namespace acoustics;
    // 1 kHz pressure wave, 504 samples (10.5 cycles) of sudden path
    // change. An instantaneous read-head jump would flip its polarity.
    Arrival ray;
    float peak = 0;
    float prior = 0;
    for (int i = 0; i < 8192; i++) {
        float delay = i < 4096 ? 0 : 504;
        if (i % 8 == 0) {
            ray.aim({{delay, 1, 0}, {delay, 1, 0}}, i == 0);
        }
        float x = float(std::cos(i * 2 * std::numbers::pi / 48));
        auto pressure = ray.sample(x);
        if (i > 0) {
            peak = std::max(peak, std::abs(prior - pressure.l));
        }
        if (pressure.r != pressure.l || (i > 4700 && std::abs(pressure.r + x) > 1.e-5)) {
            return false;
        }
        prior = pressure.l;
    }
    std::printf("Camera cut · maximum inter-sample step %.4f\n", peak);
    return peak < .14f;
}

bool continuity() {
    Sound whole, pieces;
    SoundState s{.rpm = 1200, .power = .65f, .speed = 125};
    std::array<float, 1600> a, b;
    for (int i = 0; i < 120; ++i) {
        s.speed = 125 + float(i) * .1f;
        s.range = i < 72 ? 5.f : 18.f;
        s.port.pan = std::sin(i * .15f);
        s.windUp = std::sin(i * .05f);
        s.volume = (i >= 30 && i < 60) ? 0.f : 1.f;
        s.glasses = (i / 25) & 1;
        s.echoes[0] = {.012f + .0007f * i, .29f, s.port.pan};
        s.echoes[1] = {i < 44 ? .24f : .07f, .11f, -.86f};
        s.segment = i / 77;
        whole.render(s, a.data(), 800);
        int start = 0;
        while (start < 800) {
            int length = std::min(800 - start, 1 + (i * 13 + start) % 257);
            pieces.render(s, b.data() + 2 * start, length);
            start += length;
        }
        if (a != b || (s.volume == 0 && a.back() != 0)) {
            return false;
        }
    }
    return true;
}
} // namespace

int main() {
    if (!gear()) {
        return 10;
    }
    if (!directDrive()) {
        return 9;
    }
    if (!pressure()) {
        return 1;
    }
    if (!continuity()) {
        return 2;
    }
    if (!buffet()) {
        return 3;
    }
    if (!bank()) {
        return 4;
    }
    if (!propellers()) {
        return 5;
    }
    if (!machinery()) {
        return 6;
    }
    if (!loading()) {
        return 7;
    }
    if (!head() || !outlets() || !cut()) {
        return 8;
    }
    if (!arrayCapture() || !captureSwitch() || !electronics()) {
        return 11;
    }
    if (!terrain() || !returns()) {
        return 12;
    }
    if (!rail()) {
        return 13;
    }
}
