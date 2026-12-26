#include "flight.hpp"
#include "handling.hpp"
#include <array>
#include <chrono>
#include <cstdio>
#include <string_view>

namespace {
using namespace fly;
constexpr double dt = Timeline::step;

double bank(const Airframe &a) {
    WindAxes axes(Flow(a.pose.inverse() * (a.velocity - a.wind)));
    V3 up = a.pose.inverse() * zenith;
    return deg(std::atan2(-dot(axes.side, up), dot(axes.normal, up)));
}

void combined() {
    std::puts("Direct pitch and roll, 700 m calm start. Load and body pitch rate at 45/90/120/175 "
              "degrees bank.");
    std::puts("speed pitch     n45   q45   n90   q90  n120  q120  n175  q175    max|slip| "
              "max|alpha| max detached");
    for (double speed : {95., 125., 155., 171.}) {
        for (double pitch : {-1., 0., 1.}) {
            Airframe a = launch({0, 0, 700}, 0, 0, 0, speed);
            double slip = 0, alpha = 0, detached = 0;
            std::printf("%5.0f %+5.0f  ", speed, pitch);
            for (double angle : {45., 90., 120., 175.}) {
                for (int i = 0; i < 3 * Timeline::hz && bank(a) < angle; ++i) {
                    integrate(a, {.pitch = pitch, .roll = 1.}, {}, dt);
                    slip = std::max(slip, std::abs(a.beta));
                    alpha = std::max(alpha, std::abs(a.alpha));
                    detached = std::max(detached, a.separation);
                }
                std::printf(" %5.2f %5.1f", a.load, deg(a.rates.x));
            }
            std::printf("     %5.2f %5.1f  %.3f\n", deg(slip), deg(alpha), detached);
        }
    }
}

struct Motion {
    double dRoll{}, dPitch{}, dYaw{}, eyeSide{}, finSide{}, wingUp{}, angular{};

    void track(V3 before, V3 after) {
        const V3 w = (before + after) * .5;
        const V3 a = (after - before) / dt;
        auto at = [&](V3 p) { return (cross(a, p) + cross(w, cross(w, p))) / gravity; };
        dRoll = std::max(dRoll, std::abs(deg(a.y)));
        dPitch = std::max(dPitch, std::abs(deg(a.x)));
        dYaw = std::max(dYaw, std::abs(deg(a.z)));
        eyeSide = std::max(eyeSide, std::abs(at(wyvern::eye).x));
        finSide = std::max(finSide, std::abs(at(wyvern::finCamera).x));
        wingUp = std::max(wingUp, std::abs(at(wyvern::portCamera).z));
        angular = std::max(angular, deg(length(a)));
    }
};

void taps() {
    std::puts("Keys at 700 m calm, 125 m/s. Single axis taps.");
    std::puts("ms assisted  bank roll°/s dRoll-on dRoll-off eyeSide-g  path° max-g min-g  slip°  "
              "dYaw-on/off");
    for (int count : {1, 5, 12, 20, 24, 36, 48, 60, 84, 108, 120, 144, 192}) {
        for (bool assist : {false, true}) {
            Handling h;
            auto p = launch({0, 0, 700}, 0), r = p, y = p, dive = p;
            Motion onR, offR, onY, offY;
            double rate = 0, peak = 0, low = 100, slip = 0;
            for (int i = 0; i < count + 2 * Timeline::hz; ++i) {
                auto k = h.update(i < count ? V3{1, 1, 1} : V3{}, {}, assist);
                auto br = r.rates, by = y.rates;
                integrate(p, {.pitch = k.pitch}, {}, dt);
                integrate(dive, {.pitch = -k.pitch}, {}, dt);
                integrate(r, {.roll = k.roll}, {}, dt);
                integrate(y, {.yaw = k.yaw}, {}, dt);
                (i < count ? onR : offR).track(br, r.rates);
                (i < count ? onY : offY).track(by, y.rates);
                rate = std::max(rate, deg(r.rates.y));
                peak = std::max(peak, p.load);
                low = std::min(low, dive.load);
                slip = std::max(slip, std::abs(deg(y.beta)));
            }
            std::printf("%6.1f   %c   %5.2f  %5.1f  %5.0f   %5.0f    %5.2f  %6.3f %5.2f %5.2f  "
                        "%5.2f  %5.0f %5.0f\n",
                        count * dt * 1000., assist ? 'Y' : 'N', bank(r), rate, onR.dRoll,
                        offR.dRoll, std::max(onR.eyeSide, offR.eyeSide),
                        deg(std::asin(unit(p.velocity).z)), peak, low, slip, onY.dYaw, offY.dYaw);
        }
    }
}

void rolls() {
    std::puts("Measured camera terms relative to the airframe datum, G. Hold +/-0.80 s + 0.80 s "
              "opposite, 125 m/s.");
    for (bool assist : {false, true}) {
        Handling h;
        auto r = launch({0, 0, 700}, 0);
        Motion m;
        double toFirst = 0, toZero = 0, toFull = 0;
        for (int i = 0; i < 3 * Timeline::hz; i++) {
            double pulse = i < 192 ? 1. : (i < 384 ? -1. : 0.);
            auto b = r.rates;
            integrate(r, h.update({0, pulse, 0}, {}, assist), {}, dt);
            m.track(b, r.rates);
            if (!toFirst && r.rates.y > rad(3.)) {
                toFirst = dt * (i + 1);
            }
            if (!toZero && i >= 192 && r.rates.y < 0) {
                toZero = dt * (i - 191);
            }
            if (!toFull && i >= 192 && r.rates.y < -rad(90.)) {
                toFull = dt * (i - 191);
            }
        }
        std::printf("assist=%d · first 3°/s %.1fms · reverse to 0/90°/s %.1f/%.1fms · peak "
                    "%.1f°/s² · eye %.2f · fin %.2f · wing %.2f · final bank %.3f\n",
                    assist, toFirst * 1000, toZero * 1000, toFull * 1000, m.angular, m.eyeSide,
                    m.finSide, m.wingUp, bank(r));
    }
}

void level() {
    std::puts(
        "Level held for six seconds at 125 m/s. Peak acceleration, roll response and recovery.");
    std::puts("bank slope   dRoll dPitch dYaw eyeSide   rate   t1    overshoot   dz   finalVz");
    for (double slope : {0., -15., 15.}) {
        for (double phi : {0., 15., 30., 60., 90., 120., 165., 180.}) {
            if (slope != 0. && phi != 0. && phi != 60.) {
                continue;
            }
            auto a = launch({0, 0, 700}, 0, rad(slope), rad(phi));
            Motion m;
            double rate = 0., t1 = 0., overshoot = 0.;
            for (int i = 0; i < 6 * Timeline::hz; ++i) {
                V3 b = a.rates;
                integrate(a, {.level = true}, {}, dt);
                m.track(b, a.rates);
                rate = std::max(rate, std::abs(deg(a.rates.y)));
                if (!t1 && std::abs(bank(a)) < 1.) {
                    t1 = (i + 1) * dt;
                }
                if (t1) {
                    overshoot = std::max(overshoot, -bank(a));
                }
            }
            std::printf(
                "%4.0f %4.0f   %5.0f %5.0f %5.0f %5.2f   %5.1f %5.2f   %7.3f  %6.2f %6.2f\n", phi,
                slope, m.dRoll, m.dPitch, m.dYaw, m.eyeSide, rate, t1, overshoot,
                a.location.z - 700., a.velocity.z);
        }
    }
}

void matrix() {
    std::puts("Level held for 20 s, 12 banks x 3 slopes per airspeed, 700 m calm start.");
    std::puts("speed failed bank°   climb   t1    dRoll dPitch  rate   maxLoss");
    for (double speed : {65., 80., 95., 125., 155., 171.}) {
        int failures = 0;
        Motion m;
        double residual = 0, climb = 0, lastOff = 0, peak = 0, loss = 0;
        for (double slope : {-20., 0., 20.}) {
            for (double phi :
                 {-175., -125., -90., -60., -30., 0., 30., 60., 90., 125., 175., 180.}) {
                auto a = launch({0, 0, 700}, 0, rad(slope), rad(phi), speed);
                for (int i = 0; i < 20 * Timeline::hz; ++i) {
                    V3 before = a.rates;
                    integrate(a, {.level = true}, {}, dt);
                    m.track(before, a.rates);
                    peak = std::max(peak, std::abs(deg(a.rates.y)));
                    if (std::abs(bank(a)) > 1.) {
                        lastOff = std::max(lastOff, dt * (i + 1));
                    }
                    loss = std::max(loss, 700. - a.location.z);
                }
                residual = std::max(residual, std::abs(bank(a)));
                climb = std::max(climb, std::abs(a.velocity.z));
                if (!(std::abs(bank(a)) < .1 && std::abs(a.velocity.z) < .2)) {
                    ++failures;
                }
            }
        }
        std::printf("%5.0f %4d %7.4f %7.4f %5.2f  %5.1f %5.1f  %5.1f  %5.1f\n", speed, failures,
                    residual, climb, lastOff + dt, m.dRoll, m.dPitch, peak, loss);
    }
}

void bench() {
    using Clock = std::chrono::steady_clock;
    constexpr int batch = 2048;
    std::array<V3, batch> keys{};
    std::printf("Handling state %zu bytes, batch %d ticks. Times include key reads and checksum.\n",
                sizeof(Handling), batch);
    for (int mode = 0; mode < 4; ++mode) {
        for (int i = 0; i < batch; ++i) {
            double roll = i % 512 < 192 ? 1. : i % 512 < 384 ? -1. : 0.;
            double pitch = i % 293 < 103 ? 1. : i % 293 < 189 ? -1. : 0.;
            double yaw = i % 61 < 18 ? -.53 : i % 61 < 42 ? 1. : 0.;
            keys[i] = mode == 0 ? V3{} : mode == 1 ? V3{0, roll, 0} : V3{pitch, roll, yaw};
        }
        std::array<double, 401> samples;
        Handling h;
        V3 sum{};
        for (int sample = -12; sample < int(samples.size()); ++sample) {
            auto start = Clock::now();
            for (auto key : keys) {
                auto p = h.update(key, {}, mode != 3);
                sum += V3{p.pitch, p.roll, p.yaw};
            }
            auto end = Clock::now();
            if (sample >= 0) {
                samples[sample] =
                    std::chrono::duration<double, std::nano>(end - start).count() / batch;
            }
        }
        std::sort(samples.begin(), samples.end());
        std::printf("%-10s p50/95/99 %.2f / %.2f / %.2f ns/tick · checksum %.3f\n",
                    mode == 0   ? "neutral"
                    : mode == 1 ? "roll"
                    : mode == 2 ? "all axes"
                                : "raw",
                    samples[200], samples[380], samples[396], sum.x + sum.y + sum.z);
    }
}
} // namespace

int main(int argc, char **argv) {
    if (argc > 1 && std::string_view(argv[1]) == "--bench") {
        bench();
    } else if (argc > 1 && std::string_view(argv[1]) == "--level") {
        level();
    } else if (argc > 1 && std::string_view(argv[1]) == "--matrix") {
        matrix();
    } else {
        combined();
        taps();
        rolls();
    }
}
