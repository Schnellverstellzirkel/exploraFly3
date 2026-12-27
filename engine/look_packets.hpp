#pragma once
#include "timeline.hpp"
#include <array>
#include <span>

namespace fly {
// Relative counts arriving in one display frame. An SDL timestamp
// identifies a millisecond, not a sensor sample. Coalesce only events
// in the same interval. Keep the final sum even on a very long stall.
class LookPackets {
    static constexpr int64_t ms = 1'000'000;

    struct Sample {
        uint32_t stamp;
        int64_t x, y;
    };

    static constexpr unsigned capacity = unsigned(Timeline::limit / ms) + 2;
    std::array<Sample, capacity> samples;
    unsigned count{};
    bool grouped{};

  public:
    void clear() {
        count = 0;
        grouped = false;
    }

    bool empty() const { return count == 0; }

    void push(uint32_t stamp, int32_t right, int32_t down) {
        if (!(right || down)) {
            return;
        }
        if (count == 0 || (samples[count - 1].stamp != stamp && count < capacity)) {
            // Prefix sums give the render frame and every tick the
            // same totals, with one conversion per requested boundary.
            int64_t x = count ? samples[count - 1].x : 0;
            int64_t y = count ? samples[count - 1].y : 0;
            samples[count++] = {stamp, x + right, y - down};
        } else {
            auto &s = samples[count - 1];
            s.x += right;
            s.y -= down;
            grouped = true;
        }
    }

    // Valid until the next event pump. Taking a frame transfers its
    // packets without copying storage or allocating on the input thread.
    struct Delta {
        double x{}, y{};
    };

    struct Frame {
        std::span<const Sample> data;
        uint32_t now{};
        int64_t phase{};
        double gain{};
        bool grouped{};

        Delta total() const {
            if (data.empty()) {
                return {};
            }
            return {double(data.back().x) * gain, double(data.back().y) * gain};
        }
    };

    Frame drain(uint32_t now, int64_t phase, double gain) {
        Frame frame{{samples.data(), count}, now, phase, gain, grouped};
        clear();
        return frame;
    }

    // For each completed physics tick deliver the portion of the
    // frame's motion that had arrived by its end. Carry all remaining
    // counts to the fractional display pose and the next tick.
    class Path {
        Frame frame;
        int64_t boundary, scale, span;
        bool spread;

        int64_t age(uint32_t stamp) const { return int32_t(frame.now - stamp) * ms + frame.phase; }

      public:
        Delta used;

        Path(Frame f, const Timeline &time, int64_t elapsed, Timeline::Speed speed)
            : frame(f), boundary(Timeline::denominator - time.remainder),
              scale(Timeline::hz * int(speed)),
              span(std::clamp(elapsed, int64_t{}, Timeline::limit)),
              spread(f.grouped && f.data.size() == 1 && age(f.data.front().stamp) < ms &&
                     scale * span > 0) {}

        Delta tick() {
            int64_t end = boundary;
            boundary += Timeline::denominator;
            Delta to;
            if (spread) {
                // Some backends stamp every packet when polled. With
                // no internal times reconstruct a constant hand speed.
                double f = std::min(1., double(end) / double(span * scale));
                auto sum = frame.total();
                to = {sum.x * f, sum.y * f};
            } else {
                const Sample *last = nullptr;
                while (!frame.data.empty()) {
                    auto &s = frame.data.front();
                    int64_t elapsed = span - std::clamp(age(s.stamp), int64_t{}, span);
                    if (elapsed * scale > end) {
                        break;
                    }
                    last = &s;
                    frame.data = frame.data.subspan(1);
                }
                if (!last) {
                    return {};
                }
                to = {double(last->x) * frame.gain, double(last->y) * frame.gain};
            }
            Delta d{to.x - used.x, to.y - used.y};
            used = to;
            return d;
        }
    };
};
} // namespace fly
