#include "trace.hpp"
#include "renderer.hpp"
#include <bit>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <unistd.h>

namespace fly {
namespace {
// EFT3 is little-endian. Only named scalar values cross the file boundary.
// The same field lists are used to store and restore, including signed zeros.
static_assert(std::endian::native == std::endian::little);
static_assert(sizeof(double) == 8 && std::numeric_limits<double>::is_iec559);
static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
using Inputs = std::array<uint64_t, 46>;
using History = std::array<std::array<uint64_t, 3>, 46>;
using State = std::array<uint64_t, 47>;
using HeadState = std::array<uint64_t, 16>;
using MotionState = std::array<uint64_t, 4>;
using Header = std::array<uint64_t, 3>;
constexpr uint64_t magic =
    0x03544645u | uint64_t(Timeline::hz) << 32 | uint64_t(Trace::stride) << 48;
constexpr uint64_t key = 1ull << 46, jump = key | 1, initialKey = key | 2;
// A named extension of full records only. Leave the hot delta representation
// and the position of the metering channels unchanged.
constexpr uint64_t withHead = 4, withBody = 8;
constexpr uint16_t extended = 1u << 15;
constexpr size_t snapshot = 6 + sizeof(int64_t) + sizeof(Inputs) + sizeof(State);
// A push can encode into the unused end, then commit its exact length. A cut
// is the largest possible record, including the preceding verification state.
constexpr size_t guard = snapshot + sizeof(State) + sizeof(HeadState) + sizeof(MotionState);
static_assert(6 + (std::tuple_size_v<Inputs> + 1) / 2 + sizeof(Inputs) + 8 <= guard);
constexpr size_t overhead = sizeof(Header) + sizeof(State);
constexpr auto lowBytes = [] {
    std::array<uint64_t, 9> masks{};
    for (size_t n = 1; n < masks.size(); ++n) {
        masks[n] = (masks[n - 1] << 8) | 0xff;
    }
    return masks;
}();

// Two routes can share one map. Use the high half of the same word for
// route + 1, reserving zero for a trace made without itinerary metadata.
template <class T, class F> struct ViewId {
    T &mount;
    F &roll;
};

template <class T> struct Place {
    T &region, &route;
};

// Pack the camera's two binary32 compression settings above existing mode
// bits. A recording made without compression decodes with a neutral response.
template <class B, class F> struct Mode {
    B &flag;
    F &compression;
    B *glasses = nullptr, *snap = nullptr, *pursuit = nullptr;
};

// EFT3 stores cruise and level in separate words. Keep both low bits:
// recordings predating these options decode with all additions disabled.
template <class B> struct Handling {
    B &cruise, &surge, &agile;
};

template <class B, class D> struct Fraction {
    B &level;
    D &value;
};

constexpr uint64_t signBit = 1ull << 63;

template <class I, class W, class F> auto inputs(I &input, W &wind, F visit) {
    auto &p = input.pilot;
    auto &v = input.view;
    auto &s = input.world;
    ViewId viewId{v.mount, v.rollOffset};
    Place id{s.region, s.route};
    Mode sensor{s.sensor.automatic, s.sensor.compression, &s.sensor.glasses, &v.snap, &v.pursuit};
    Mode meter{s.temporal, s.measuredCompression};
    auto &l = s.light;
    auto &w = s.weather;
    Handling mode{p.cruise, p.surge, p.agile};
    Fraction ice{p.level, w.ice};
    auto &b = s.wind;
    auto &g = s.gustOffset;
    return visit(p.pitch, p.roll, p.yaw, p.boost, p.brake, mode, ice, wind.x, wind.y, wind.z,
                 viewId, v.pan, v.tilt, v.verticalFov, v.distance, id, l.sun.x, l.sun.y, l.sun.z,
                 l.exposure, s.density, w.wind.x, w.wind.y, w.wind.z, w.offset.x, w.offset.y,
                 w.offset.z, w.base, w.cover, b.speed, b.fetch, b.direction.x, b.direction.y,
                 b.direction.z, g.x, g.y, g.z, s.timeOffset, s.strength, s.turbulence, sensor,
                 s.sensor.compensation, s.sensor.shutter, meter, s.measuredGain, s.measuredShutter);
}

template <class H, class F> auto pose(H &h, F visit) {
    auto &s = h.shoulder;
    auto &r = h.turn;
    return visit(h.pan.value, h.pan.rate, h.tilt.value, h.tilt.rate, s.value.x, s.value.y,
                 s.value.z, s.rate.x, s.rate.y, s.rate.z, r.value.x, r.value.y, r.value.z, r.rate.x,
                 r.rate.y, r.rate.z);
}

template <class H, class F> auto motion(H &h, F visit) {
    return visit(h.panAcceleration, h.tiltAcceleration, h.twist.value, h.twist.rate);
}

// Old EFT3 checkpoints contain the legacy spring state. Keep its exact update
// order isolated from live flight so existing recordings can still be checked
// at every seek, including a cut in the middle of a glance.
void previousGlance(HeadMotion &memory, const Airframe &before, const Airframe &after, double yaw,
                    double pitch, bool cockpit, double dt = Timeline::step) {
    auto &pan = memory.pan, &tilt = memory.tilt;
    auto &shoulder = memory.shoulder, &turn = memory.turn;
    if (dt <= 0.) {
        return;
    }
    {
        double dx = std::remainder(yaw - pan.value, 2. * pi);
        double dy = pitch - tilt.value;
        // A common bandwidth preserves diagonal direction. Include the
        // deceleration distance so bandwidth doesn't spike when passing
        // through a target at speed. See research/rhythm/GLANCES.md.
        constexpr double coast = .18;
        double reach = std::sqrt(dx * dx + dy * dy +
                                 coast * coast * (pan.rate * pan.rate + tilt.rate * tilt.rate));
        double omega = 3. + 1. / (.012 + .007 * deg(reach));
        pan.approach(pan.value + dx, omega, dt);
        pan.value = std::remainder(pan.value, 2. * pi);
        tilt.approach(pitch, omega, dt);
    }
    // An external observer can pan, but is not in the seat.
    if (!cockpit) {
        return;
    }

    V3 f = HeadMotion::support(before, after, dt);
    // Bound each component separately. The exploration drive can
    // otherwise suppress the lateral response or push through the pad.
    double side = HeadMotion::soft(-f.x * 1.6), surge = HeadMotion::soft(-f.y * 1.3);
    double drop = HeadMotion::soft((f.z - 1.) * .62);
    double sweep = HeadMotion::soft(pan.rate / rad(98.));
    double nod = HeadMotion::soft(tilt.rate / rad(75.));
    double down = std::max(0., -std::sin(tilt.value));
    double leftRight = std::sin(pan.value);
    double aft = .5 * (1. - std::cos(pan.value));
    double brace = 1. - .32 * std::abs(drop);
    // The torso follows the chin with a delay. Lean around the seat
    // to look behind, or forward to inspect instruments. This motion
    // has parallax even when electronic correction steadies the horizon.
    V3 follow{.038 * leftRight + .016 * sweep, .053 * down * down + .030 * aft,
              -.018 * down - .013 * sweep * sweep + .009 * nod};
    V3 slip{.022 * side, .020 * surge, -.028 * drop};
    shoulder.approach(follow * brace + slip, 14., dt);

    // Roll partially toward earth-up in the current sightline. At
    // inverted or vertical attitudes this projection has no pole.
    V3 up = after.pose.inverse() * zenith;
    V3 right{std::cos(pan.value), -leftRight, 0.};
    double horizon = dot(up, right);
    double tiltBack = HeadMotion::soft(after.rates.y * .72);
    double lookIn = HeadMotion::soft(-after.rates.z * 3. + after.rates.y * .25);
    V3 rotation{rad(-1.9 * drop - 2.6 * sweep * sweep - 1.25 * surge + 1.45 * nod),
                rad(11.5 * horizon - 3.5 * tiltBack + 3.7 * leftRight + 5.9 * sweep + 2.8 * side),
                rad(-3.9 * lookIn - 1.25 * side)};
    turn.approach(rotation * brace, 21., dt);
}

struct PoseMismatch final : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Recordings from 7a6a1a8 stored instantaneous displacement in the springs.
// Preserve their add/subtract rounding at every tick and compare the raw
// state at checkpoints. Expose just the underlying springs to the renderer.
struct LegacyShake {
    V3 travel, turn;

    static double buffetDrive(const Airframe &s) {
        if (s.speed <= 15.) {
            return 0.;
        }
        double rho = airDensity(s.location.z);
        double q = (rho * s.speed * s.speed) / (1.225 * 125. * 125.);
        double qScale = q / (.35 + q);
        double highG = ramp(2.2, 5.2, std::abs(s.load));
        double highQ = .45 * ramp(1.65, 3.2, q) + .35 * saturate(s.boost);
        double effective = s.alpha - Wyvern::zero;
        double onset = effective >= 0. ? Wyvern::onset : Wyvern::inverted;
        double margin = std::abs(effective) / onset;
        double preStall = .55 * ramp(.74, 1.02, margin) + .85 * saturate(s.separation);
        return qScale * saturate(highG + preStall + highQ);
    }

    static LegacyShake offsets(const Airframe &s) {
        if (s.rpm <= 0. && s.speed <= 15.) {
            return {};
        }
        V3 tremor{}, travel{};
        if (s.rpm > 0.) {
            double rpmFrac = std::clamp(s.rpm / 1200., 0., 1.4);
            double engineLoad = .35 + .65 * saturate(s.power) + .25 * saturate(s.boost);
            double propAmp = rpmFrac * rpmFrac * engineLoad;
            double p4 = 4. * s.rotorPhase;
            double p8 = 8. * s.rotorPhase;
            tremor += {propAmp * (.00022 * std::sin(p4) + .00011 * std::sin(p8 + .42)),
                       propAmp * (.00018 * std::cos(p4 + .31) - .00010 * std::sin(p8 + 1.15)),
                       propAmp * (.00014 * std::sin(p4 + 1.24) + .00007 * std::cos(p8 + .67))};
        }
        if (s.speed > 15.) {
            double rho = airDensity(s.location.z);
            double q = (rho * s.speed * s.speed) / (1.225 * 125. * 125.);
            double slipAmp = .000085 * (q / (.6 + q));
            double s1 =
                2. * s.rotorPhase + .21 * s.location.x + .16 * s.location.y - .14 * s.location.z;
            double s2 =
                2. * s.rotorPhase - .18 * s.location.x + .23 * s.location.y + .11 * s.location.z;
            double s3 =
                2. * s.rotorPhase + .12 * s.location.x - .22 * s.location.y + .19 * s.location.z;
            tremor += {slipAmp * std::sin(s1), slipAmp * .82 * std::cos(s2),
                       slipAmp * .65 * std::sin(s3 + .7)};
            double buffet = buffetDrive(s);
            if (buffet > 0.) {
                double b1 =
                    s.rotorPhase + .24 * s.location.x + .17 * s.location.y + .13 * s.location.z;
                double b2 =
                    s.rotorPhase - .19 * s.location.x + .25 * s.location.y - .16 * s.location.z;
                double swell = .72 + .28 * std::sin(.055 * s.location.x - .041 * s.location.y +
                                                    .063 * s.location.z);
                double amp = buffet * swell;
                double pitchWave = .58 * std::sin(b1) + .42 * std::sin(b2 + 1.13);
                double rollWave = .54 * std::cos(b1 + .62) - .46 * std::sin(b2 + .29);
                double yawWave = .52 * std::sin(b2 + 1.94) + .48 * std::cos(b1 + 2.31);
                tremor += {amp * .0042 * pitchWave, amp * .0034 * rollWave, amp * .0024 * yawWave};
                travel = {amp * .0016 * std::cos(b2 + .47), amp * .0009 * std::sin(b1 + 1.71),
                          amp * .0022 * (.60 * std::sin(b1 + .33) + .40 * std::cos(b2 + .89))};
            }
        }
        return {travel, tremor};
    }
};

template <class A, class F> auto dynamics(A &a, auto &&rig, F visit) {
    auto &x = a.location;
    auto &v = a.velocity;
    auto &q = a.pose;
    auto &r = a.rates;
    auto &c = a.controls;
    auto &stick = c.stick.value;
    auto &rate = c.stick.rate;
    auto &p = a.actuators;
    Handling mode{p.cruise, p.surge, p.agile};
    Fraction boost{p.level, a.boost};
    // Wind is already stored alongside the Pilot in each input.
    return visit(x.x, x.y, x.z, v.x, v.y, v.z, q.w, q.v.x, q.v.y, q.v.z, r.x, r.y, r.z, stick.x,
                 stick.y, stick.z, rate.x, rate.y, rate.z, c.power.value, c.power.rate,
                 c.flaps.value, c.flaps.rate, a.separation, p.pitch, p.roll, p.yaw, p.boost,
                 p.brake, mode, boost, a.load, a.thrust, a.speed, a.alpha, a.beta, a.power, a.rpm,
                 a.rotorPhase, a.pathSlope, a.lever, rig.lag.x, rig.lag.y, rig.lag.z, rig.angle.x,
                 rig.angle.y, rig.angle.z);
}

uint64_t encode(double v) {
    return std::bit_cast<uint64_t>(v);
}

template <class T, class F> uint64_t encode(ViewId<T, F> v) {
    return v.mount | (uint64_t(std::bit_cast<uint32_t>(v.roll)) << 32);
}

template <class T> uint64_t encode(Place<T> v) {
    return v.region | (uint64_t(v.route + 1u) << 32);
}

template <class B, class F> uint64_t encode(Mode<B, F> v) {
    return v.flag | uint64_t(std::bit_cast<uint32_t>(v.compression)) << 1 |
           uint64_t(v.glasses && *v.glasses) << 33 | uint64_t(v.snap && *v.snap) << 34 |
           uint64_t(v.pursuit && *v.pursuit) << 35;
}

template <class B> uint64_t encode(Handling<B> v) {
    return v.cruise | (uint64_t(v.surge) << 1) | (uint64_t(v.agile) << 2);
}

template <class B, class D> uint64_t encode(Fraction<B, D> v) {
    // [0,1] leaves bit 62 clear. Shift magnitude up one bit and preserve
    // the sign of zero separately. This also keeps subnormals exact.
    uint64_t bits = encode(v.value);
    if (bits > encode(1.) && bits != signBit) {
        throw std::invalid_argument("Invalid trace fraction");
    }
    return (bits & signBit) | (bits << 1) | v.level;
}

constexpr auto packWords = [](auto... values) { return std::array{encode(values)...}; };

template <bool check, size_t N> auto unpack(const std::array<uint64_t, N> &words) {
    return [&words](auto &...values) {
        static_assert(sizeof...(values) == N);
        size_t i = 0;
        auto get = [&]<class T>(T &v) {
            uint64_t bits = words[i++];
            if constexpr (std::is_same_v<T, ViewId<uint32_t, float>>) {
                v.mount = uint32_t(bits);
                v.roll = std::bit_cast<float>(uint32_t(bits >> 32));
                if (check && !(std::abs(v.roll) <= float(pi))) {
                    throw std::runtime_error("Invalid chase rotation");
                }
            } else if constexpr (std::is_same_v<T, Place<uint32_t>>) {
                v.region = uint32_t(bits);
                v.route = uint32_t(bits >> 32) - 1u;
            } else if constexpr (std::is_same_v<T, Mode<bool, float>>) {
                v.flag = bool(bits & 1);
                v.compression = std::bit_cast<float>(uint32_t(bits >> 1));
                if (v.glasses) {
                    *v.glasses = bool(bits & (1ull << 33));
                }
                if (v.snap) {
                    *v.snap = bool(bits & (1ull << 34));
                }
                if (v.pursuit) {
                    *v.pursuit = bool(bits & (1ull << 35));
                }
                if (check && ((bits >> (v.pursuit ? 36 : 33)) ||
                              !(v.compression >= 0 && v.compression <= 1))) {
                    throw std::runtime_error("Invalid trace compression");
                }
            } else if constexpr (std::is_same_v<T, Handling<bool>>) {
                if (check && bits > 7) {
                    throw std::runtime_error("Invalid trace handling");
                }
                v.cruise = bool(bits & 1);
                v.surge = bool(bits & 2);
                v.agile = bool(bits & 4);
            } else if constexpr (std::is_same_v<T, Fraction<bool, double>>) {
                v.level = bool(bits & 1);
                v.value = std::bit_cast<double>((bits & signBit) | ((bits & ~signBit) >> 1));
                if (check && !(v.value >= 0. && v.value <= 1.)) {
                    throw std::runtime_error("Invalid trace fraction");
                }
            } else if constexpr (std::is_same_v<T, double>) {
                v = std::bit_cast<double>(bits);
                if (check && !std::isfinite(v)) {
                    throw std::runtime_error("Non-finite trace value");
                }
            } else {
                if (check && bits > std::numeric_limits<T>::max()) {
                    throw std::runtime_error("Invalid trace field");
                }
                v = T(bits);
            }
        };
        (get(values), ...);
    };
}

// The common case fits a 16-bit mask. The extra 32 bits are present only for
// environment changes or a checkpoint. The mask omits unchanged channels.
uint64_t difference(const Inputs &a, const Inputs &b) {
    uint64_t mask = 0;
    for (size_t i = 0; i < 15; ++i) {
        mask |= uint64_t(a[i] != b[i]) << i;
    }
    if (std::memcmp(a.data() + 15, b.data() + 15, sizeof(a) - 15 * sizeof(uint64_t)) != 0) {
        for (size_t i = 15; i < a.size(); ++i) {
            mask |= uint64_t(a[i] != b[i]) << i;
        }
    }
    return mask;
}

std::byte *writeMask(std::byte *dest, uint64_t mask) {
    uint16_t tag = mask & (extended - 1);
    if (mask >= extended) {
        tag |= extended;
    }
    std::memcpy(dest, &tag, sizeof(tag));
    dest += sizeof(tag);
    if (tag & extended) {
        uint32_t high = mask >> 15;
        std::memcpy(dest, &high, sizeof(high));
        dest += sizeof(high);
    }
    return dest;
}

// Exact integer prediction on the bit patterns of *changed* samples. Modular
// unsigned differences also work across exponent changes and sign flips.
// For each channel, h holds the previous first, second and third differences.
void remember(std::array<uint64_t, 3> &h, uint64_t delta) {
    auto second = delta - h[0];
    h = {delta, second, second - h[1]};
}

uint64_t zigzag(uint64_t u) {
    return (u << 1) ^ -(u >> 63);
}

unsigned width(uint64_t u) {
    return (std::bit_width(u) + 7) >> 3;
}

// One nibble per residual. 0..8 mean that many bytes of fourth difference.
// 9..15 mean 1..7 bytes of first difference, helpful on abrupt control edges.
size_t packDelta(std::byte *dest, uint64_t mask, const Inputs &last, const Inputs &current,
                 History &history) {
    auto *widths = dest;
    auto *p = dest + (std::popcount(mask) + 1) / 2;
    unsigned k = 0;
    for (; mask; mask &= mask - 1, ++k) {
        auto i = std::countr_zero(mask);
        auto &h = history[i];
        uint64_t delta = current[i] - last[i];
        uint64_t a = zigzag(delta), b = zigzag(delta - (h[0] + h[1] + h[2]));
        remember(h, delta);
        unsigned na = width(a), nb = width(b);
        bool direct = na < nb;
        uint64_t value = direct ? a : b;
        unsigned length = std::min(na, nb);
        unsigned digit = length + (direct ? 8 : 0);
        if (k & 1) {
            widths[k >> 1] |= std::byte(digit << 4);
        } else {
            widths[k >> 1] = std::byte(digit);
        }
        // The extra guarded storage covers the final partial word.
        std::memcpy(p, &value, sizeof(value));
        p += length;
    }
    return size_t(p - dest);
}

struct Record {
    bool full, cut, hasHead, hasBody;
    HeadState head;
    MotionState body;
    const std::byte *before{};
    int64_t tick{};
    State state;
    size_t size;

    Record(std::span<const std::byte> bytes, Inputs &input, History &history, bool peek = false) {
        const auto *p = bytes.data();
        auto take = [&](auto &value) {
            if (size_t(p - bytes.data()) + sizeof(value) > bytes.size()) {
                throw std::runtime_error("Incomplete trace record");
            }
            std::memcpy(&value, p, sizeof(value));
            p += sizeof(value);
        };
        uint16_t tag;
        take(tag);
        uint64_t mask = tag;
        if (tag & extended) {
            uint32_t high;
            take(high);
            mask = (tag & (extended - 1)) | (uint64_t(high) << 15);
        }
        full = mask >= key;
        hasHead = full && (mask & withHead);
        hasBody = hasHead && (mask & withBody);
        if (hasHead) {
            mask &= ~(withHead | withBody);
        }
        cut = mask == jump || mask == initialKey;
        if (full) {
            if (mask != key && !cut) {
                throw std::runtime_error("Unknown trace record");
            }
            take(tick);
            take(input);
            take(state);
            if (hasHead) {
                take(head);
                if (hasBody) {
                    take(body);
                }
            }
            if (!peek) {
                history = {};
            }
            if (mask == jump) {
                if (size_t(p - bytes.data()) + sizeof(State) > bytes.size()) {
                    throw std::runtime_error("Incomplete trace cut");
                }
                before = p;
                p += sizeof(State);
            }
        } else {
            size_t digits = (std::popcount(mask) + 1) / 2;
            if (size_t(p - bytes.data()) + digits > bytes.size()) {
                throw std::runtime_error("Incomplete trace widths");
            }
            const auto *widths = p;
            p += digits;
            unsigned k = 0;
            for (; mask; mask &= mask - 1, ++k) {
                auto i = std::countr_zero(mask);
                unsigned digit = (std::to_integer<unsigned>(widths[k >> 1]) >> (4 * (k & 1))) & 15;
                unsigned length = digit > 8 ? digit - 8 : digit;
                uint64_t u = 0;
                size_t left = bytes.size() - size_t(p - bytes.data());
                if (left >= sizeof(u)) {
                    std::memcpy(&u, p, sizeof(u));
                    u &= lowBytes[length];
                } else {
                    if (left < length) {
                        throw std::runtime_error("Incomplete trace residual");
                    }
                    std::memcpy(&u, p, length);
                }
                p += length;
                auto &h = history[i];
                auto delta = (u >> 1) ^ -(u & 1);
                if (digit <= 8) {
                    delta += h[0] + h[1] + h[2];
                }
                input[i] += delta;
                if (!peek) {
                    remember(h, delta);
                }
            }
        }
        size = size_t(p - bytes.data());
    }
};

uint64_t interval(uint32_t numerator, uint32_t denominator) {
    if (!numerator || !denominator) {
        throw std::invalid_argument("Invalid trace frame rate");
    }
    return uint64_t(Timeline::hz) * denominator;
}

// Intermediate film samples never change the cursor or the authoritative
// timeline. Keep discontinuous controls and time origins on the old side.
void present(TraceInput &from, const TraceInput &to, double f) {
    from.pilot = to.pilot;
    auto &v = from.view;
    auto &u = to.view;
    if (v.mount == u.mount) {
        v.pan += std::remainder(u.pan - v.pan, 2 * pi) * f;
        v.tilt = std::lerp(v.tilt, u.tilt, f);
        v.verticalFov = std::lerp(v.verticalFov, u.verticalFov, f);
        v.distance = std::lerp(v.distance, u.distance, f);
        double roll =
            v.rollOffset + std::remainder(double(u.rollOffset) - v.rollOffset, 2 * pi) * f;
        v.rollOffset = float(std::remainder(roll, 2 * pi));
    }
    auto &a = from.world;
    const auto &b = to.world;
    if (a.region != b.region) {
        return;
    }
    auto blend = [f](double &x, double y) { x = std::lerp(x, y, f); };
    auto mix = [&](V3 &x, V3 y) {
        blend(x.x, y.x);
        blend(x.y, y.y);
        blend(x.z, y.z);
    };
    auto direction = [f](V3 &x, V3 y) {
        if (norm2(y - x) > 0) {
            x = unit(x + (y - x) * f, x);
        }
    };
    direction(a.light.sun, b.light.sun);
    blend(a.light.exposure, b.light.exposure);
    blend(a.density, b.density);
    mix(a.weather.wind, b.weather.wind);
    mix(a.weather.offset, b.weather.offset);
    blend(a.weather.base, b.weather.base);
    blend(a.weather.cover, b.weather.cover);
    blend(a.weather.ice, b.weather.ice);
    blend(a.wind.speed, b.wind.speed);
    blend(a.wind.fetch, b.wind.fetch);
    direction(a.wind.direction, b.wind.direction);
    mix(a.gustOffset, b.gustOffset);
    if (a.sensor.automatic == b.sensor.automatic) {
        blend(a.sensor.compensation, b.sensor.compensation);
        a.sensor.compression = std::lerp(a.sensor.compression, b.sensor.compression, float(f));
        if (a.sensor.shutter > 0 && b.sensor.shutter > 0) {
            blend(a.sensor.shutter, b.sensor.shutter);
        }
    }
    if (a.measuredGain > 0 && b.measuredGain > 0 && a.measuredShutter > 0 &&
        b.measuredShutter > 0) {
        blend(a.measuredGain, b.measuredGain);
        blend(a.measuredShutter, b.measuredShutter);
        a.measuredCompression = std::lerp(a.measuredCompression, b.measuredCompression, float(f));
    }
}

// FNV-1a for accidental file corruption. This runs only on save/load.
uint64_t checksum(const Header &h, std::span<const std::byte> data, const State &tail) {
    uint64_t hash = 14695981039346656037ull;
    auto add = [&](std::span<const std::byte> bytes) {
        for (auto v : bytes) {
            hash = (hash ^ std::to_integer<uint8_t>(v)) * 1099511628211ull;
        }
    };
    add(std::as_bytes(std::span(h).first<2>()));
    add(data);
    add(std::as_bytes(std::span(tail)));
    return hash;
}
} // namespace

TraceWorld TraceWorld::capture(const Scene &s, uint32_t region, double timeOffset,
                               Exposure measured) {
    return {region,           s.light,    s.density,
            s.weather,        s.wind,     s.gustOffset,
            timeOffset,       1.,         1.,
            s.sensor,         s.temporal, measured.gain,
            measured.shutter, UINT32_MAX, measured.compression};
}

void TraceSample::apply(Scene &s, bool lockExposure) const {
    const auto &w = input.world;
    s.time = w.timeOffset + seconds();
    s.light = w.light;
    s.density = w.density;
    s.weather = w.weather;
    s.wind = w.wind;
    s.gustOffset = w.gustOffset;
    s.sensor = w.sensor;
    s.temporal = w.temporal;
    if (lockExposure && w.measuredGain > 0 && w.measuredShutter > 0) {
        s.light.exposure = w.measuredGain;
        s.sensor = {false,
                    0.,
                    w.measuredShutter,
                    w.measuredCompression,
                    w.sensor.glasses,
                    w.sensor.automatic && !w.sensor.glasses};
    }
}

Trace::Trace(size_t budget, bool preTouch) : budget_(budget) {
    if (budget < snapshot || budget > UINT32_MAX) {
        throw std::invalid_argument("Invalid trace byte budget");
    }
    data_ = std::make_unique_for_overwrite<std::byte[]>(budget + guard);
    size_t entries = 1 + budget / (snapshot + 2 * (stride - 1));
    if (preTouch) {
        std::memset(data_.get(), 0, budget + guard);
        checkpoints_.resize(entries);
        checkpoints_.clear();
    } else {
        checkpoints_.reserve(entries);
    }
}

void Trace::begin(const Airframe &start, const TraceInput &input, int64_t simTick, RigMemory memory,
                  const HeadMotion *head) {
    if (simTick < 0) {
        throw std::invalid_argument("Negative trace tick");
    }
    used_ = 0;
    oldGlances_ = legacyShake_ = false;
    checkpoints_.clear();
    count_ = 0;
    full_ = false;
    stabilization_ = RigStabilizer(start.rates, memory);
    if (!push(start, input, true, simTick, head)) {
        throw std::invalid_argument("Trace budget cannot hold initial camera snapshot");
    }
}

bool Trace::push(const Airframe &after, const TraceInput &input, bool cut, int64_t simTick,
                 const HeadMotion *head) {
    if (!data_) {
        throw std::logic_error("Trace has no recording buffer");
    }
    if (full_) {
        return false;
    }
    bool initial = used_ == 0;
    if (initial && !(cut && simTick >= 0)) {
        throw std::logic_error("Trace requires an initial snapshot");
    }
    if (simTick < -1) {
        throw std::invalid_argument("Negative trace tick");
    }
    if (simTick == -1) {
        if (clock_ == INT64_MAX) {
            throw std::overflow_error("Trace tick overflow");
        }
        simTick = clock_ + 1;
    }
    cut |= simTick - clock_ != 1;
    uint32_t index = count_ + !initial;
    bool checkpoint = index % stride == 0;
    Inputs values = inputs(input, after.wind, packWords);
    uint64_t mask = initial      ? initialKey
                    : cut        ? jump
                    : checkpoint ? key
                                 : difference(lastInput_, values);
    auto *dest =
        writeMask(data_.get() + used_, mask | ((head && mask >= key) ? withHead | withBody : 0));
    auto put = [&](const auto &value) {
        std::memcpy(dest, &value, sizeof(value));
        dest += sizeof(value);
    };
    if (initial) {
        stabilization_ = RigStabilizer(after.rates, stabilization_.memory());
    } else {
        if (cut) {
            stabilization_ = RigStabilizer(after.rates);
        } else {
            stabilization_.advance(after.rates);
        }
    }
    auto state = dynamics(after, stabilization_.memory(), packWords);
    if (mask >= key) {
        put(simTick);
        put(values);
        put(state);
        if (head) {
            put(pose(*head, packWords));
            put(motion(*head, packWords));
        }
        if (mask == jump) {
            put(lastState_);
        }
        history_ = {};
    } else {
        beforeInput_ = lastInput_;
        beforeHistory_ = history_;
        dest += packDelta(dest, mask, lastInput_, values, history_);
    }
    auto end = size_t(dest - data_.get());
    if (end > budget_) {
        full_ = true;
        return false;
    }
    if (cut) {
        segment_ = index;
    }
    if (checkpoint) {
        checkpoints_.push_back({uint32_t(used_), segment_});
    }
    lastSnapshot_ = mask >= key;
    lastOffset_ = used_;
    used_ = end;
    lastState_ = state;
    lastInput_ = values;
    clock_ = simTick;
    count_ = index;
    return true;
}

bool Trace::stamp(Exposure measured) {
    if (!data_ || !used_ || full_) {
        return false;
    }
    // The meter channels are at the end of the canonical input vector.
    constexpr size_t first = std::tuple_size_v<Inputs> - 3;
    auto *meter = lastInput_.data() + first;
    bool temporal = bool(*meter & 1);
    auto next = packWords(Mode{temporal, measured.compression}, measured.gain, measured.shutter);
    std::array old{meter[0], meter[1], meter[2]};
    if (next == old) {
        return true;
    }
    auto *record = data_.get() + lastOffset_;
    if (lastSnapshot_) {
        std::memcpy(meter, next.data(), sizeof(next));
        auto *target = record + 6 + sizeof(int64_t) + first * sizeof(uint64_t);
        std::memcpy(target, next.data(), sizeof(next));
        return true;
    }
    // Only the tail can move. Rewind the predictor to the preceding tick so
    // that the stream is identical to one recorded with the final reading.
    auto replace = [&](const auto &values) {
        std::memcpy(meter, values.data(), sizeof(values));
        history_ = beforeHistory_;
        auto mask = difference(beforeInput_, lastInput_);
        auto *dest = writeMask(record, mask);
        dest += packDelta(dest, mask, beforeInput_, lastInput_, history_);
        return size_t(dest - data_.get());
    };
    auto end = replace(next);
    if (end > budget_) {
        replace(old);
        full_ = true;
        return false;
    }
    used_ = end;
    return true;
}

uint64_t Trace::frames(uint32_t numerator, uint32_t denominator) const {
    uint64_t d = interval(numerator, denominator);
    uint64_t t = uint64_t(count_) * numerator;
    return t / d + (t % d != 0);
}

size_t Trace::bytes() const {
    return !data_ || used_ == 0 ? 0 : used_ + overhead;
}

void Trace::save(const char *path) const {
    if (!bytes()) {
        throw std::logic_error("Cannot save an empty trace");
    }
    if (!path || !*path) {
        throw std::invalid_argument("Missing trace path");
    }
    Header h{magic, count_ | (uint64_t(used_) << 32)};
    h[2] = checksum(h, stream(), lastState_);
    std::string tmp = std::string(path) + ".XXXXXX";
    int fd = mkstemp(tmp.data());
    if (fd < 0) {
        throw std::runtime_error("Cannot create trace file");
    }
    auto *out = fdopen(fd, "wb");
    bool ok = false;
    if (out) {
        ok = std::fwrite(h.data(), sizeof(h), 1, out) == 1 &&
             std::fwrite(data_.get(), used_, 1, out) == 1 &&
             std::fwrite(lastState_.data(), sizeof(lastState_), 1, out) == 1;
        ok = std::fclose(out) == 0 && ok;
    } else {
        close(fd);
    }
    if (!ok || std::rename(tmp.c_str(), path) != 0) {
        std::remove(tmp.c_str());
        throw std::runtime_error("Cannot save trace");
    }
}

Trace Trace::load(const char *path, size_t maxBytes) {
    if (!path || !*path) {
        throw std::invalid_argument("Missing trace path");
    }
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    auto length = in.tellg();
    Header h;
    in.seekg(0);
    if (!in.read(reinterpret_cast<char *>(h.data()), sizeof(h)) || h[0] != magic) {
        throw std::runtime_error("Cannot load this trace format");
    }
    size_t size = h[1] >> 32;
    uint32_t count = uint32_t(h[1]);
    if (size > maxBytes || size < snapshot + 2ull * count ||
        length != std::streamoff(size + overhead)) {
        throw std::runtime_error("Invalid trace size");
    }
    Trace t(size);
    t.used_ = size;
    if (!in.read(reinterpret_cast<char *>(t.data_.get()), size) ||
        !in.read(reinterpret_cast<char *>(t.lastState_.data()), sizeof(State)) ||
        checksum(h, t.stream(), t.lastState_) != h[2]) {
        throw std::runtime_error("Corrupt trace");
    }
    // Validate the records and build the sparse index before any physics probe.
    size_t offset = 0;
    TraceSample sample;
    bool seenHead = false;
    uint32_t probe = 0;
    RigMemory memory;
    for (uint32_t i = 0; i <= count; ++i) {
        Record r(t.stream().subspan(offset), t.lastInput_, t.history_);
        if (r.full != (r.cut || (i % stride == 0)) || (i == 0 && !r.cut) ||
            (r.cut && bool(r.before) != (i != 0))) {
            throw std::runtime_error("Missing or misplaced trace checkpoint");
        }
        if (r.cut) {
            t.segment_ = i;
        }
        if (i % stride == 0) {
            t.checkpoints_.push_back({uint32_t(offset), t.segment_});
        }
        if (r.cut) {
            t.clock_ = r.tick;
        } else if (t.clock_ == INT64_MAX || (r.full && r.tick != t.clock_ + 1)) {
            throw std::runtime_error("Discontinuous trace");
        } else {
            ++t.clock_;
        }
        if (r.full) {
            dynamics(sample.aircraft, memory, unpack<true>(r.state));
            if (r.hasHead) {
                pose(sample.head, unpack<true>(r.head));
                if (seenHead && t.oldGlances_ == r.hasBody) {
                    throw std::runtime_error("Mixed head motion formats in one flight");
                }
                seenHead = true;
                t.oldGlances_ = !r.hasBody;
                if (r.hasBody) {
                    motion(sample.head, unpack<true>(r.body));
                }
            }
        }
        auto previousMount = sample.input.view.mount;
        inputs(sample.input, sample.aircraft.wind, unpack<true>(t.lastInput_));
        if (!probe && r.hasBody && !r.cut && previousMount == 0 && sample.input.view.mount == 0 &&
            !sample.input.view.snap && (sample.aircraft.rpm > 0. || sample.aircraft.speed > 15.)) {
            probe = i;
        }
        if (t.clock_ < 0 ||
            !(sample.input.view.verticalFov > 0 && sample.input.view.verticalFov < pi)) {
            throw std::runtime_error("Invalid trace time or field of view");
        }
        offset += r.size;
    }
    if (offset != size) {
        throw std::runtime_error("Extra trace records");
    }
    dynamics(sample.aircraft, memory, unpack<true>(t.lastState_));
    t.stabilization_ = RigStabilizer(sample.aircraft.rates, memory);
    t.count_ = count;
    t.full_ = true; // A loaded stream exactly fills its allocation.
    // The short-lived format had no version bit. Probe just one interval
    // ending in an unsnapped cockpit sample with vibration. Step into the
    // checkpoint so its recorded values cannot replace the prediction.
    // Neither decoder gets a tolerance or an exemption from verification.
    if (probe) {
        auto check = [&] {
            Playback p(t);
            p.at(probe - 1);
            p.at(probe);
        };
        try {
            check();
        } catch (const PoseMismatch &) {
            t.legacyShake_ = true;
            check();
        }
    }
    return t;
}

void Trace::verify() const {
    Playback p(*this);
    for (uint32_t i = 1; i <= count_; ++i) {
        p.at(i);
    }
}

Playback::Playback(const Trace &trace) : trace_(trace) {
    if (!trace_.bytes()) {
        throw std::logic_error("Cannot play an empty trace");
    }
    read(true);
}

void Playback::read(bool restore) {
    Record r(trace_.stream().subspan(offset_), input_, history_);
    auto &a = current_.aircraft;
    auto &rig = current_.stabilization;
    V3 wind;
    auto priorMount = current_.input.view.mount;
    inputs(current_.input, wind, unpack<false>(input_));
    const auto &v = current_.input.view;
    if (r.before && !restore &&
        std::memcmp(dynamics(a, rig.memory(), packWords).data(), r.before, sizeof(State)) != 0) {
        throw std::runtime_error("Flight replay diverged before cut " + std::to_string(position_));
    }
    if (r.cut) {
        current_.segment = position_;
    }
    if (restore || r.cut) {
        RigMemory memory;
        dynamics(a, memory, unpack<false>(r.state));
        rig = RigStabilizer(a.rates, memory);
        a.wind = wind;
        current_.tick = r.tick;
        if (r.hasHead) {
            current_.head = HeadMotion();
            pose(current_.head, unpack<false>(r.head));
            if (r.hasBody) {
                motion(current_.head, unpack<false>(r.body));
            }
        } else {
            current_.head = HeadMotion(v.pan, v.tilt);
        }
    } else {
        const auto previous = a;
        integrate(a, current_.input.pilot, wind, Timeline::step);
        // An omitted motor record initializes from the direct angles on
        // a seek. Sequential playback must produce the same state here.
        if (priorMount != v.mount || v.snap || (r.full && !r.hasHead)) {
            current_.head = HeadMotion(v.pan, v.tilt);
        } else if (trace_.oldGlances_) {
            previousGlance(current_.head, previous, a, v.pan, v.tilt, v.mount == 0);
        } else {
            current_.head.advance(previous, a, v.pan, v.tilt, v.mount == 0, Timeline::step,
                                  v.pursuit);
        }
        rig.advance(a.rates);
        ++current_.tick;
    }
    if (trace_.oldGlances_) {
        current_.head.twist.value = HeadMotion::torso(current_.head.pan.value);
    }
    LegacyShake shake{};
    if (trace_.legacyShake_ && v.mount == 0) {
        shake = LegacyShake::offsets(a);
        if (!restore && !r.cut && priorMount == v.mount && !v.snap) {
            current_.head.shoulder.value += shake.travel;
            current_.head.turn.value += shake.turn;
        }
    }
    current_.cut = r.cut;
    offset_ += r.size;
    if (r.full || position_ == trace_.count_) {
        auto check = dynamics(a, rig.memory(), packWords);
        if ((r.full && check != r.state) ||
            (r.hasBody && motion(current_.head, packWords) != r.body) ||
            (position_ == trace_.count_ && check != trace_.lastState_) ||
            encode(a.wind.x) != encode(wind.x) || encode(a.wind.y) != encode(wind.y) ||
            encode(a.wind.z) != encode(wind.z)) {
            throw std::runtime_error("Flight replay diverged at tick " + std::to_string(position_));
        }
        if (r.hasHead && pose(current_.head, packWords) != r.head) {
            throw PoseMismatch("Head replay diverged at tick " + std::to_string(position_));
        }
    }
    if (trace_.legacyShake_ && v.mount == 0) {
        current_.head.shoulder.value -= shake.travel;
        current_.head.turn.value -= shake.turn;
    }
}

const TraceSample &Playback::at(uint32_t tick) {
    if (tick > trace_.count_) {
        throw std::out_of_range("Trace tick out of range");
    }
    if (tick < position_ || tick - position_ >= Trace::stride) {
        auto block = tick / Trace::stride;
        position_ = block * Trace::stride;
        offset_ = trace_.checkpoints_[block].offset;
        current_.segment = trace_.checkpoints_[block].segment;
        read(true);
    }
    while (position_ < tick) {
        ++position_;
        read(false);
    }
    return current_;
}

TraceSample Playback::frame(uint64_t i, uint32_t numerator, uint32_t denominator) {
    uint64_t step = interval(numerator, denominator);
    if (i > uint64_t(trace_.count_) * numerator / step) {
        throw std::out_of_range("Trace frame out of range");
    }
    uint64_t t = i * step;
    TraceSample s = at(uint32_t(t / numerator));
    uint64_t remainder = t % numerator;
    if (!remainder) {
        return s;
    }
    double f = s.fraction = double(remainder) / numerator;
    auto next = input_;
    Record r(trace_.stream().subspan(offset_), next, history_, true);
    if (!r.cut) {
        TraceInput target = s.input;
        V3 wind;
        inputs(target, wind, unpack<false>(next));
        auto before = s.aircraft;
        integrate(s.aircraft, target.pilot, wind, f * Timeline::step);
        const auto &v = s.input.view;
        if (trace_.oldGlances_) {
            previousGlance(s.head, before, s.aircraft, v.pan, v.tilt, v.mount == 0,
                           f * Timeline::step);
        } else {
            s.head.advance(before, s.aircraft, v.pan, v.tilt, v.mount == 0, f * Timeline::step,
                           v.pursuit);
        }
        s.stabilization.advance(s.aircraft.rates, f * Timeline::step);
        present(s.input, target, f);
    }
    return s;
}
} // namespace fly
