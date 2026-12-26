#include "flight.hpp"
#include "rhythm.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace {
using namespace fly;
constexpr double h = Timeline::step;

void require(bool ok, const char *message) {
    if (!ok) {
        std::fprintf(stderr, "rhythm test failed, %s\n", message);
        std::exit(1);
    }
}

void invariants() {
    V3 steady{-.2, 1.1, .37};
    RigStabilizer s(steady);
    for (int i = 0; i < 1000; ++i) {
        s.advance(steady);
    }
    require(norm2(s.correction()) == 0., "steady turn offset");
    s.advance(-steady, 0.);
    s.advance(steady);
    require(norm2(s.correction()) == 0., "pause changes rate");
    s.advance(-steady);
    auto body = orientation(rad(100.), rad(85.), rad(142.));
    Camera c{{-8.3e5, 1.2e6, 12.5},
             orientation(rad(-45.), rad(-75.), rad(270.)),
             rad(65.),
             .045,
             .012,
             .034};
    Camera d = s.apply(c, body);
    require(norm2(d.eye - c.eye) == 0. && d.verticalFov == c.verticalFov &&
                d.nearPlane == c.nearPlane && d.offsetX == c.offsetX && d.offsetY == c.offsetY,
            "rig geometry or sample changed");
    require(length(cross(d.axes.right, d.axes.forward) - d.axes.up) < 1e-14 &&
                std::abs(norm2(d.axes.forward) - 1.) < 1e-14,
            "handedness");
    auto r = s.correction();
    require(length(d.axes.right - body.world(spin(r) * body.local(c.axes.right))) < 1e-14,
            "axis convention");
    for (int i = 0; i < 2000; ++i) {
        s.advance({std::sin(.039 * i) * 20., std::sin(.065 * i) * 12., std::cos(.016 * i) * 18.});
        require(length(s.correction()) < RigStabilizer::limit, "cap exceeded");
    }
    V3 quiet{-.8, 0., .1};
    for (int i = 0; i < 3000; ++i) {
        s.advance(quiet);
    }
    require(length(s.correction()) < 1.e-14, "unwinding");
    s = RigStabilizer(quiet);
    require(norm2(s.correction()) == 0., "launch resets state");
}

void pilotGeometry() {
    const Point pivot{-8209., 4761., 127.};
    RigStabilizer s;
    for (int i = 0; i < 8192; ++i) {
        const auto body = orientation(.05 * i, .032 * i, .014 * i);
        const auto head = orientation(-.013 * i, -.009 * i);
        const Camera original{
            pivot + head.world({-.069, .106, .055}), head, rad(43.), .035, .0012, -.0017};
        const Camera idle = RigStabilizer().pilot(original, body, pivot);
        require(norm2(idle.eye - original.eye) == 0. &&
                    norm2(idle.axes.forward - original.axes.forward) == 0.,
                "free look changes at rest");
        s.advance({std::sin(.011 * i), 2 * std::cos(.03 * i), .06 * std::sin(.1 * i)});
        const auto r = s.headTurn();
        const auto camera = s.pilot(original, body, pivot);
        require(length(r) < RigStabilizer::headLimit, "pilot correction cap");
        const V3 lever = original.eye - pivot;
        const Rotation headQ = spin(body.world(r));
        require(length((camera.eye - pivot) - headQ * lever) < 2e-12, "head pivot drift");
        require(length(camera.eye - original.eye) <= RigStabilizer::headLimit * length(lever),
                "excessive lens displacement");
        const auto eis = spin(body.world(s.correction()));
        require(length(camera.axes.forward - eis * (headQ * head.forward)) < 1e-14 &&
                    length(cross(camera.axes.right, camera.axes.forward) - camera.axes.up) < 1e-14,
                "pilot rotation convention");
        require(camera.verticalFov == original.verticalFov &&
                    camera.nearPlane == original.nearPlane && camera.offsetX == original.offsetX &&
                    camera.offsetY == original.offsetY,
                "pilot lens parameters changed");
    }
}

void analytic() {
    constexpr long double slow = 1.L / .32L, fast = 1.L / .024L;
    double worst = 0., partition = 0.;
    for (double dt : {h / 10000., h / 13., h, .021, .1}) {
        RigStabilizer s, split;
        V3 acceleration = {.38, -2.16, .65};
        for (int i = 0; i < 480; ++i) {
            double t = (i + 1) * dt;
            V3 u = acceleration * t;
            s.advance(u, dt);
            split.advance(acceleration * (t - .73 * dt), dt * .27);
            split.advance(u, dt * .73);
            // Closed form for a constant slope beginning with zero lag.
            long double q = std::exp(-slow * t), p = std::exp(-fast * t);
            long double coefficient = ((q - p) / (fast - slow) - (1 - p) / fast) / slow;
            V3 ref = acceleration * double(coefficient);
            ref = ref / std::sqrt(1. + norm2(ref) / std::pow(RigStabilizer::limit, 2));
            worst = std::max(worst, length(ref - s.correction()));
            partition = std::max({partition, length(split.correction() - s.correction()),
                                  length(split.headTurn() - s.headTurn())});
        }
    }
    std::printf("constant acceleration max error %.3g rad, 27/73 split %.3g rad\n", worst,
                partition);
    require(worst < 2e-13 && partition < 2e-13, "step response error");
}

void checkpoints() {
    V3 previous{1.3, .7, -.5};
    RigStabilizer reference(previous);
    for (int i = 0; i < 2048; ++i) {
        RigMemory state = reference.memory();
        RigStabilizer replay(previous, state);
        V3 next{std::sin(.17 * i), 1.8 * std::cos(.095 * i), std::sin(.01 * i)};
        reference.advance(next);
        replay.advance(next);
        auto a = reference.memory(), b = replay.memory();
        require(norm2(a.lag - b.lag) == 0. && norm2(a.angle - b.angle) == 0. &&
                    norm2(reference.correction() - replay.correction()) == 0. &&
                    norm2(reference.headTurn() - replay.headTurn()) == 0.,
                "replay memory");
        previous = next;
    }
}

void response() {
    std::printf("sine frequency Hz, body mounted gain, reference, pilot gain, reference\n");
    for (double f : {.25, .5, 1., 2., 5., 8., 10., 15., 20., 25.}) {
        double w = 2 * pi * f, amplitude = rad(.001);
        RigStabilizer s(east * (w * amplitude));
        double sum = 0., pilotSum = 0.;
        for (int i = 1; i <= 16 * Timeline::hz; ++i) {
            double a = w * i * h;
            s.advance(east * (w * amplitude * std::cos(a)));
            double out = std::sin(a) + s.correction().x / amplitude;
            if (i > 8 * Timeline::hz) {
                sum += out * out;
                const double pilot = out + s.headTurn().x / amplitude;
                pilotSum += pilot * pilot;
            }
        }
        double gain = std::sqrt(sum / (4 * Timeline::hz));
        double ref =
            std::hypot(1., (.32 + .024) * w) / (std::hypot(1., .32 * w) * std::hypot(1., .024 * w));
        const double pilot = std::sqrt(pilotSum / (4 * Timeline::hz));
        const double pilotRef = std::hypot(1., (.32 + .024 - .24) * w) /
                                (std::hypot(1., .32 * w) * std::hypot(1., .024 * w));
        std::printf("%5.2f   %.6f   %.6f   %.6f   %.6f\n", f, gain, ref, pilot, pilotRef);
        require(std::abs(gain - ref) < .022, "small signal response");
        require(gain < 1.064, "excess low frequency amplification");
        require(std::abs(pilot - pilotRef) < .022 && pilot < 1., "pilot frequency response");
    }
}

void reversal() {
    // Reversing roll is a hard case for a memoryless speed limiter. Check
    // the spurious third harmonic of the physical head rotation directly.
    RigStabilizer s;
    std::array<double, 4> x{}, y{};
    for (int i = 0; i < 24 * Timeline::hz; ++i) {
        const double phase = pi * i * h;
        const V3 rates = north * (rad(60.) * std::sin(phase));
        s.advance(rates);
        if (i < 4 * Timeline::hz) {
            continue;
        }
        const auto m = s.memory();
        const double turn = -.24 * (rates.y + m.lag.y + m.angle.y / .32);
        const double speedOnly = turn / std::hypot(1., turn / RigStabilizer::headLimit);
        for (int j = 0; j < 4; ++j) {
            const double a = phase * ((j & 1) ? 3. : 1.);
            const double v = j < 2 ? speedOnly : s.headTurn().y;
            x[j] += v * std::cos(a);
            y[j] += v * std::sin(a);
        }
    }
    auto harmonic = [&](int k) { return std::hypot(x[k], y[k]); };
    const double original = harmonic(1) / harmonic(0), result = harmonic(3) / harmonic(2);
    std::printf("0.5 Hz roll third harmonic ratio, speed-only %.6f pilot %.6f\n", original, result);
    require(result < .08 && result < original * .3, "pilot roll reversal harmonics");
}

void flight() {
    Airframe a = launch({0., 0., 950.}, rad(43.));
    RigStabilizer s(a.rates);
    double maxRate = 0., maxAngle = 0., maxChange = 0., quiet = 0.;
    for (int i = 0; i < 14 * Timeline::hz; ++i) {
        double t = i * h;
        Pilot input;
        if (t >= 3 && t < 3.6) {
            input.roll = .6;
        }
        if (t >= 5 && t < 5.6) {
            input.roll = -.6;
        }
        if (t >= 7 && t < 7.7) {
            input.pitch = .25;
        }
        if (t >= 8.5 && t < 9.2) {
            input.pitch = -.25;
        }
        RigStabilizer shadow = s;
        V3 before = s.correction();
        integrate(a, input, {}, h);
        s.advance(a.rates);
        shadow.advance(a.rates, h);
        require(norm2(shadow.correction() - s.correction()) < 1.e-25,
                "fixed and predictor paths differ");
        double r = length(s.correction());
        require(std::isfinite(r) && r <= RigStabilizer::limit, "flight cap");
        maxAngle = std::max(maxAngle, r);
        maxRate = std::max(maxRate, length(a.rates));
        maxChange = std::max(maxChange, length(s.correction() - before));
        if (t < 3.) {
            quiet = std::max(quiet, r);
        }
    }
    std::printf(
        "flight peak body rate %.3f deg/s, offset %.4f deg, change %.5f deg/tick, quiet %.6f deg\n",
        deg(maxRate), deg(maxAngle), deg(maxChange), deg(quiet));
    require(maxRate > rad(10.) && maxAngle > rad(.01), "flight controls exercise");
}

template <class Run> void bench(const char *label, Run run) {
    constexpr int batch = 2048;
    std::array<double, 129> t{};
    double guard = 0.;
    for (double &time : t) {
        auto begin = std::chrono::steady_clock::now();
        for (int j = 0; j < batch; ++j) {
            guard += run(j);
        }
        auto end = std::chrono::steady_clock::now();
        time = std::chrono::duration<double, std::nano>(end - begin).count() / batch;
    }
    std::sort(t.begin(), t.end());
    std::printf("%-26s p50 %6.2f p95 %6.2f p99 %6.2f ns, check %.5f\n", label, t[64], t[122],
                t[127], guard);
}

void timed() {
    std::array<V3, 128> rate{};
    for (int i = 0; i < 128; ++i) {
        rate[i] = {std::sin(.064 * i), std::sin(.014 * i), std::cos(.11 * i)};
    }
    RigStabilizer s(rate[0]);
    Camera c{{-8500., 3010., 65.}, orientation(.1, .2, .3), rad(60.)};
    auto body = orientation(.5, .2, .05);
    bench("control sample", [&](int j) { return rate[j & 127].x; });
    bench("physics tick + read", [&](int j) {
        s.advance(rate[j & 127]);
        return s.correction().x;
    });
    bench("tick and apply", [&](int j) {
        s.advance(rate[j & 127]);
        Camera r = s.apply(c, body);
        asm volatile("" : "+m"(r));
        return r.axes.forward.z;
    });
    bench("predict and apply", [&](int j) {
        auto tmp = s;
        tmp.advance(rate[j & 127], h * (j & 255) / 256.);
        Camera r = tmp.apply(c, body);
        asm volatile("" : "+m"(r));
        return r.axes.forward.z;
    });
    const Point pivot = c.eye - V3{-.069, .106, .055};
    bench("tick and pilot", [&](int j) {
        s.advance(rate[j & 127]);
        Camera r = s.pilot(c, body, pivot);
        asm volatile("" : "+m"(r));
        return r.axes.forward.z;
    });
    bench("predict and pilot", [&](int j) {
        auto tmp = s;
        tmp.advance(rate[j & 127], h * (j & 255) / 256.);
        Camera r = tmp.pilot(c, body, pivot);
        asm volatile("" : "+m"(r));
        return r.axes.forward.z;
    });
}
} // namespace

int main(int argc, char **argv) {
    std::printf("rig state %zu B\n", sizeof(fly::RigStabilizer));
    invariants();
    pilotGeometry();
    analytic();
    checkpoints();
    response();
    reversal();
    flight();
    if (argc > 1 && std::string_view(argv[1]) == "--bench") {
        timed();
    }
}
