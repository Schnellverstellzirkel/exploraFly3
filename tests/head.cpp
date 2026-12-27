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
        check((h.pan.value >= previous || std::abs(h.pan.value - target) < rad(.003)) &&
                  h.pan.value <= target + rad(.003),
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
    double bend = std::abs(deg(h.tilt.value + .4 * h.pan.value));
    check(h.pan.rate > 0 && bend > .5 && bend < 12., "Elevation did not lead the diagonal");
    double priorPitch = h.tilt.rate;
    double priorTwist = h.twist.value;
    h.aim(rad(-40.), rad(17.), Timeline::step);
    check(h.pan.value > previous && h.pan.rate > 0 && h.tilt.rate * priorPitch > 0,
          "Turn lost angular momentum on reversal");
    for (int i = 0; i < 480; ++i) {
        h.aim(rad(-40.), rad(17.), Timeline::step);
    }
    check(std::abs(h.pan.value - rad(-40.)) < 1e-8, "Missed return");
    HeadMotion wrap(rad(179.), 0.);
    wrap.aim(rad(-179.), 0., Timeline::step, false);
    check(wrap.pan.rate > 0, "External look took the long arc across the rear seam");
    Airframe a;
    HeadMotion seated;
    for (int i = 0; i < 960; ++i) {
        seated.advance(a, a, rad(815.), rad(-800.), true);
        check(seated.pan.value < HeadMotion::panStop + rad(.01) &&
                  seated.tilt.value > HeadMotion::lowStop - rad(.01),
              "Exceeded cockpit stop");
    }
    check(std::abs(seated.twist.value - HeadMotion::twistStop) < 1.e-10 &&
              seated.twist.value > priorTwist,
          "No shoulder check at the stop");
    bool forward = false;
    for (int i = 0; i < 480; ++i) {
        seated.advance(a, a, rad(-124.), 0., true);
        if (std::abs(seated.pan.value) < rad(1.1)) {
            forward = true;
        }
        check(seated.pan.value < HeadMotion::panStop + rad(.01), "Wrapped behind the seat");
    }
    check(forward && seated.pan.value < rad(-123.), "Shoulder reversal must cross forward");
    HeadMotion noise;
    for (int i = 0; i < 4800; ++i) {
        noise.advance(a, a, (i % 2 ? 1. : -1.) * HeadMotion::panStop, 0., true);
        check(std::abs(noise.pan.value) < rad(3.), "Amplified alternating commands");
    }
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
    check(p.x < -.008 && p.y > .035 && p.z < -.010, "No shoulder movement in a down look");
    b = a;
    b.pose = attitude(rad(180.), 0., rad(60.));
    b.velocity = (b.pose * zenith - zenith) * (gravity * Timeline::step);
    for (int i = 0; i < 480; ++i) {
        h.advance(a, b, 0., 0., true);
    }
    check(h.turn.value.y < rad(-4) && h.turn.value.y > rad(-15.), "Missing partial counter-bank");
}

// Neither an alternating motor command nor a changing pitch sign
// may bias a steady centre. Exercise full neck travel and shorter
// reversals as well as roll coupling at the diagonal.
void pursuit() {
    Airframe a;
    double drift = 0., coast = 0., residual = 0.;
    for (int period : {1, 2, 4, 8, 12, 16, 24, 32, 48, 64, 96, 128, 144, 240, 480, 980}) {
        for (double yaw : {.01, .1, 1., 2., 5., 15., 32., 60., 90., 124.}) {
            for (double pitch : {-69., -25., -7., 0., 13., 77.}) {
                HeadMotion h;
                for (int i = 0; i < 2400; ++i) {
                    double sign = (i / period) % 2 ? 1. : -1.;
                    h.advance(a, a, rad(sign * yaw), rad(sign * pitch), true, Timeline::step, true);
                    check(std::abs(h.pan.value) < rad(126.) && std::abs(h.tilt.value) < rad(86.),
                          "Unbounded motor response");
                    if (period == 1) {
                        drift = std::max(drift, std::abs(deg(h.pan.value)));
                    }
                }
                for (int i = 1; i <= 480; ++i) {
                    h.advance(a, a, 0., 0., true, Timeline::step, true);
                    if (i > 300) {
                        residual = std::max(residual, deg(std::hypot(h.pan.value, h.tilt.value)));
                    }
                }
            }
        }
    }
    HeadMotion h;
    for (int i = 0; i < 96; ++i) {
        h.advance(a, a, rad(41. * (i + 1) / 96.), 0., true, Timeline::step, true);
    }
    double at = h.pan.value;
    for (int i = 0; i < 24; ++i) {
        h.advance(a, a, rad(41.), 0., true, Timeline::step, true);
    }
    coast = deg(h.pan.value - at);
    printf("Glasses · alternating %.3f° · residual %.6f° · 100 ms travel %.2f°\n", drift, residual,
           coast);
    check(drift < 2. && residual < .01 && coast > 4. && coast < 14.,
          "Pursuit or release outside envelope");
}
} // namespace

int main() {
    measure(.25, .02, .075);
    measure(5., .05, .11);
    measure(41., .14, .25);
    measure(73., .23, .36);
    measure(96., .27, .42);
    reversal();
    seat();
    pursuit();
}
