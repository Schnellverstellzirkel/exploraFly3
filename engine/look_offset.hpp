#pragma once
#include "eyewear.hpp"
#include "look_packets.hpp"

namespace fly {
// A voluntary movement relative to an already moving head. A recorded
// camera includes the carrier's inertia, seat loads and stabilization.
// Apply only the additional neck and shoulder displacement.
class LookOffset {
    LookPackets packets;
    HeadMotion current;
    Timeline clock;
    int64_t phase{};
    double pan{}, tilt{};
    bool active{};

    void move(LookPackets::Delta d) {
        pan = std::clamp(pan + d.x, -1.1, 1.1);
        tilt = std::clamp(tilt + d.y, -.75, .75);
    }

    void advance(HeadMotion &h, double dt, bool glasses) const {
        const Airframe level{};
        h.advance(level, level, pan, tilt, true, dt, glasses);
    }

    static bool home(const HeadMotion &h) {
        return std::abs(h.pan.value) + std::abs(h.tilt.value) + std::abs(h.twist.value) +
                       std::abs(h.pan.rate) + std::abs(h.tilt.rate) + std::abs(h.twist.rate) +
                       std::abs(h.panAcceleration) + std::abs(h.tiltAcceleration) <
                   1e-8 &&
               norm2(h.shoulder.value) + norm2(h.shoulder.rate) + norm2(h.turn.value) +
                       norm2(h.turn.rate) <
                   1e-16;
    }

  public:
    void push(uint32_t stamp, int32_t right, int32_t down) { packets.push(stamp, right, down); }

    void centre() {
        packets.clear();
        pan = tilt = 0.;
    }

    void reset() {
        centre();
        current = HeadMotion{};
        active = false;
    }

    // Steer on wall time even when the carrier is paused or in slow
    // motion. Keep the fractional prediction out of subsequent ticks.
    void apply(Camera &camera, int64_t ns, uint32_t now, double gain, bool glasses) {
        ns = std::clamp(ns, int64_t{}, Timeline::limit);
        phase = (phase + ns) % 1'000'000;
        if (!active && packets.empty()) {
            clock.remainder = (clock.remainder + ns * Timeline::hz * int(Timeline::Speed::normal)) %
                              Timeline::denominator;
            return;
        }
        auto raw = packets.drain(now, phase, gain);
        auto total = raw.total();
        constexpr auto speed = Timeline::Speed::normal;
        LookPackets::Path sweep(raw, clock, ns, speed);
        clock.advance(ns, speed, [&](int64_t) {
            move(sweep.tick());
            advance(current, Timeline::step, glasses);
        });
        move({total.x - sweep.used.x, total.y - sweep.used.y});
        if (pan == 0. && tilt == 0. && home(current)) {
            reset();
            return;
        }
        active = true;
        auto visible = current;
        advance(visible, clock.lead(), glasses);
        if (glasses) {
            visible = wearable::glance(visible);
        }
        auto pose = seated::solve(visible, {}, visible.turn.value);
        constexpr auto lens = wyvern::eye + eyewear::corner;
        const auto axis = pose.head.axes();
        auto &base = camera.axes;
        camera.eye = camera.eye + base.world(pose.onHead(lens) - lens);
        base = {base.world(axis.right), base.world(axis.forward), base.world(axis.up)};
    }
};
} // namespace fly
