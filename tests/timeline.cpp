#include "timeline.hpp"
#include "rotation.hpp"
#include <cstdio>
using namespace fly;
using Speed = Timeline::Speed;

struct Sampler {
    Timeline time;
    Rotation pose;
    Point location{490000., -480000., 100.};

    void operator()(int64_t tick) {
        V3 rates{.21, 1.1 * (tick % 7 - 3), -1.66};
        pose = advance(pose, rates, rates, Timeline::step);
        location += (pose * north) * (Timeline::step * 118);
    }
};

int main() {
    Sampler base;
    double worst = 0;
    for (int fps : {30, 59, 60, 143, 144, 240, 500, 1650}) {
        Sampler s;
        int64_t start = 0;
        for (int i = 1; i <= fps * 60; i++) {
            int64_t stop = (i * 1000000000LL) / fps;
            s.time.advance(stop - start, Speed::normal, s);
            worst = std::max(worst, std::abs(s.time.shown() - 1e-9 * stop));
            start = stop;
        }
        if (s.time.tick != 14400 || s.time.remainder != 0) {
            return 1;
        }
        if (fps == 30) {
            base = s;
        }
        if (norm2(s.location - base.location) > 0 || norm2(s.pose.v - base.pose.v) > 0) {
            return 2;
        }
    }
    Sampler s;
    s.time.advance(1, Speed::normal, s);
    s.time.advance(1000000000000, Speed::paused, s);
    s.time.advance(99999999, Speed::normal, s);
    s.time.advance(100000000, Speed::quarter, s);
    s.time.advance(100000000, Speed::half, s);
    s.time.advance(1800000000, Speed::twice, s);
    printf("Time · 8 cadences identical across 14400 ticks · peak clock error %.3g s · stall "
           "clipped to %lld ms\n",
           worst, (long long)(1800000000 - s.time.lost) / 1000000);
    return s.time.tick == 90 && s.time.remainder == 0 && s.time.lost == 1700000000 && worst < 2e-14
               ? 0
               : 3;
}
