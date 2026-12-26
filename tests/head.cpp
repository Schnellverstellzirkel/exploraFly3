#include "head.hpp"
#include <cstdio>
#include <stdexcept>

namespace {
using namespace fly;

void check(bool valid, const char *why) {
    if (!valid) {
        throw std::runtime_error(why);
    }
}

void measure(double degrees, double low, double high) {
    HeadMotion h;
    double target = rad(degrees);
    double ten = 0., ninety = 0., peak = 0.;
    for (int i = 1; i <= 480; ++i) {
        double previous = h.pan.value;
        h.aim(target, 0., Timeline::step);
        peak = std::max(peak, h.pan.rate);
        double t = i * Timeline::step;
        if (!ten && h.pan.value >= .1 * target) {
            ten = t;
        }
        if (!ninety && h.pan.value >= .9 * target) {
            ninety = t;
        }
        check(h.pan.value >= previous - 1e-14 && h.pan.value <= target + 1.e-12,
              "Glance overshoot");
    }
    printf("Look %6.2f°   10–90%% %.3f s    peak %6.1f°/s\n", degrees, ninety - ten, deg(peak));
    check(ninety - ten >= low && ninety - ten <= high, "Look timing outside envelope");
    check(std::abs(h.pan.value - target) < 1.e-9, "Head never settles");
}

void reversal() {
    HeadMotion h;
    for (int i = 0; i < 60; ++i) {
        h.aim(rad(75.), rad(-30.), Timeline::step);
    }
    auto previous = h.pan.value;
    check(h.pan.rate > 0 && std::abs(h.tilt.value + .4 * h.pan.value) < 1e-10, "Diagonal arc");
    h.aim(rad(-40.), rad(17.), Timeline::step);
    check(h.pan.value > previous && h.pan.rate > 0, "Turn lost angular momentum on reversal");
    for (int i = 0; i < 480; ++i) {
        h.aim(rad(-40.), rad(17.), Timeline::step);
    }
    check(std::abs(h.pan.value - rad(-40.)) < 1e-8, "Missed return");
    HeadMotion wrap(rad(179.), 0.);
    wrap.aim(rad(-179.), 0., Timeline::step);
    check(wrap.pan.rate > 0, "Long arc across rear seam");
}

void seat() {
    Airframe a, b;
    b.velocity = -zenith * (gravity * Timeline::step);
    check(norm2(HeadMotion::support(a, b, Timeline::step)) < 1e-20, "Unloaded seat");
    b.velocity = {};
    b.rates = north * .01;
    check(HeadMotion::support(a, b, Timeline::step).x > 0, "Wrong roll axis");
    b.rates = {};
    b.velocity = {.04, 5., .12};
    HeadMotion h;
    for (int i = 0; i < 240; ++i) {
        h.advance(a, b, 0., 0., true);
    }
    V3 p = h.shoulder.value;
    check(p.z < -.015 && p.x < -.01 && p.y < -.01 && p.y >= -.021, "Seat loading");
    for (int i = 0; i < 480; ++i) {
        h.advance(a, a, 0., 0., true);
    }
    check(norm2(h.shoulder.value) < 1.e-17, "Residual shift");
    for (int i = 0; i < 480; ++i) {
        h.advance(a, a, rad(-71.), rad(-56.), true);
    }
    p = h.shoulder.value;
    check(p.x < -.027 && p.y > .035 && p.z < -.010, "No shoulder movement in a down look");
    b = a;
    b.pose = attitude(rad(180.), 0., rad(60.));
    b.velocity = (b.pose * zenith - zenith) * (gravity * Timeline::step);
    for (int i = 0; i < 480; ++i) {
        h.advance(a, b, 0., 0., true);
    }
    check(h.turn.value.y < rad(-4) && h.turn.value.y > rad(-15.), "Missing partial counter-bank");
}
} // namespace

int main() {
    measure(.25, .02, .075);
    measure(5., .1, .2);
    measure(41., .35, .53);
    measure(73., .45, .60);
    measure(96., .5, .7);
    reversal();
    seat();
}
