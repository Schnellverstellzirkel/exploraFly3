#include "controls.hpp"
#include <cstdio>
using namespace fly;

int main() {
    double worst = 0;
    for (int i = 0; i < 360; i++) {
        V3 dir = orientation(rad(i)).forward;
        double last = 0;
        for (int r = 0; r <= 1200; r++) {
            V3 v = stick(.001 * r * dir.x, .001 * r * dir.y);
            double amp = length(v);
            if (amp + 1e-12 < last || amp > 1 + 1e-12) {
                return 1;
            }
            if ((r <= 105 && amp > 1e-15) || (r >= 970 && amp < 1 - 1e-12)) {
                return 2;
            }
            if (amp > 1e-8) {
                worst = std::max(worst, length(unit(v) - dir));
            }
            last = amp;
        }
    }
    Controls c, d;
    Pilot right{.roll = 1}, brake{.boost = 1, .brake = 1};
    double at25 = 0, at83 = 0;
    for (int i = 1; i <= 240; i++) {
        auto v = c.update(i <= 24 ? right : Pilot{}, 1. / 240.);
        if (i == 6) {
            at25 = v.roll;
        }
        if (i == 20) {
            at83 = v.roll;
        }
        if (v.roll < 0 || v.roll > 1) {
            return 3;
        }
    }
    d.update(right, .1);
    d.update({}, .9);
    auto blocked = d.update(brake, 1.);
    printf("Control · 360 directions error %.3g · step response at 25/83ms %.3f/%.3f · opposed "
           "power %.3g\n",
           worst, at25, at83, blocked.boost);
    if (!(worst < 1e-13 && at25 > .3 && at83 > .90 && blocked.boost < 1e-8)) {
        return 4;
    }
    Controls e;
    e.update(right, .1);
    e.update({}, .9);
    if (length(c.stick.value - e.stick.value) > 1e-12) {
        return 5;
    }
}
