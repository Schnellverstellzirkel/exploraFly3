#include "wind.hpp"
#include "wind.thermal.hpp"
#include "flight.hpp"
#include "timeline.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>

using namespace fly;

namespace {
void require(bool ok, const char *what) {
    if (!ok) {
        std::fprintf(stderr, "Wind failed · %s\n", what);
        std::exit(1);
    }
}

Terrain plateau() {
    Terrain t;
    t.origin = {-5500, -5500};
    t.width = t.height = 1100;
    t.values.assign(t.width * t.height, (128 + 100) * 16);
    return t;
}

void profiles() {
    Wind w;
    w.sun = -zenith;
    w.turbulence = 0;
    Terrain sea, hill = plateau();
    auto speed = [&](const Terrain &field, double h, double z = 0.) {
        return length(w.sample(field, {0, 0, h + z}, 0));
    };
    double s10 = speed(sea, 10), l10 = speed(hill, 10, 100);
    std::printf("Mean wind at 10 m · sea %.3f m/s · land %.3f m/s · aloft %.3f m/s\n", s10, l10,
                length(w.aloft()));
    require(std::abs(s10 - w.breeze.speed) < 1e-12 && l10 > .6 * s10 && l10 < .88 * s10,
            "surface roughness");
    require(speed(sea, 0) == 0 && speed(hill, -1, 100) == 0, "no wind underground");
    for (double z = 1; z < 900; ++z) {
        require(speed(sea, z) >= speed(sea, z - 1) &&
                    speed(hill, z, 100) >= speed(hill, z - 1, 100),
                "increasing profile");
    }
    require(length(w.sample(sea, {1, 7, 3000}, 800) - w.aloft()) < 1.e-12, "wind aloft");
    w.breeze.direction = {0, 2, 1};
    w.strength = .5;
    require(length(w.sample(sea, {0, 0, 10}, 23) - north * (.5 * s10)) < 1.e-12,
            "custom direction and strength");
    w.strength = 0;
    require(norm2(w.sample(hill, {0, 0, 410}, 3)) == 0., "calm");
}

Terrain ridge() {
    auto t = plateau();
    for (int x = 0; x < t.width; ++x) {
        double d = std::abs(t.origin.x + x * gridStep);
        double z = std::max(-50., 180. - .9 * d);
        for (int y = 0; y < t.height; ++y) {
            t.values[y * t.width + x] = uint16_t((128 + z) * 16);
        }
    }
    return t;
}

void shelter() {
    Terrain wall = ridge();
    Wind w;
    w.sun = -zenith;
    w.turbulence = 0;
    w.breeze.direction = east;
    auto coast = [&](double x, double z = 10.) { return w.sample(wall, {x, 0, z}, 1.).x; };
    double open = coast(-270), lee = coast(270), recovered = coast(1700);
    std::printf("Ridge shadow at sea · open %.3f · lee %.3f · far %.3f m/s\n", open, lee,
                recovered);
    require(lee < .6 * open && recovered > .9 * open && coast(270, 600) > open,
            "wind shadow and recovery");
    w.breeze.direction = -east;
    require(std::abs(coast(-270) + lee) < 1e-10, "reversed wind shadow");
}

void translation() {
    Terrain local = ridge(), remote = local;
    V3 offset{std::ldexp(1., 33), -std::ldexp(1., 33), 0.};
    remote.origin += offset;
    Wind w;
    w.turbulence = 0.;
    double worst = 0.;
    for (double heading : {0., 25., 45., 89., 113., 220., 285.}) {
        w.breeze.direction = orientation(rad(heading)).forward;
        for (double x = -6700.25; x < 6700.; x += 43.125) {
            Point p{x, x * .75, 190.};
            V3 v = w.sample(local, p, 0.), large = w.sample(remote, p + offset, 0.);
            worst = std::max(worst, length(v - large));
        }
    }
    std::printf("Terrain flow at ±2³³ m · peak shift %.3g m/s\n", worst);
    require(worst < 1.e-10, "terrain-relative interpolation");
}

void recirculation() {
    Terrain wall = ridge();
    Wind w;
    w.sun = -zenith;
    w.breeze.direction = east;
    w.breeze.speed = 8.;
    for (double h : {55., 130.}) {
        double slowest = w.breeze.speed, lift = 0, first = 1000., last = 0;
        for (double x = 90.; x <= 670.; x += 10.) {
            Point p{x, 0, wall.ground({x, 0}) + h};
            V3 mean{};
            for (int i = 0; i < 220; ++i) {
                mean += w.sample(wall, p, i * 8.15);
            }
            mean *= 1. / 220;
            slowest = std::min(slowest, mean.x);
            lift = std::max(lift, mean.z);
            if (mean.x < 0) {
                first = std::min(first, x);
                last = x;
            }
        }
        std::printf("Lee roll at %.0f m · slowest %+.3f · peak lift %.3f m/s · extent %.0f m\n", h,
                    slowest, lift, std::max(0., last - first));
        if (h < 100.) {
            require(slowest < -1. && slowest > -3. && lift > .3 && last - first > 180.,
                    "low-level reverse flow and updraft");
        } else {
            require(slowest > 0., "forward flow above the roll");
        }
    }
}

void potentialFlow() {
    Terrain base = plateau(), wave = base;
    Wind w;
    w.sun = -zenith;
    w.turbulence = 0;
    double sum = 0, peak = 0;
    int n = 0;
    // At a crest the linear solution accelerates normal to the ridge.
    // A quarter wavelength upstream it lifts, downstream it sinks.
    for (double wavelength : {400., 960., 1800., 3000.}) {
        double k = 2 * pi / wavelength, amplitude = .055 / k;
        for (int x = 0; x < wave.width; ++x) {
            double z = 100. + amplitude * std::cos(k * (wave.origin.x + x * gridStep));
            wave.values[x] = uint16_t(std::round((128 + z) * 16));
        }
        for (int y = 1; y < wave.height; ++y) {
            std::copy_n(wave.values.begin(), wave.width, wave.values.begin() + wave.width * y);
        }
        for (double bearing : {0., 28., 54., 90., 129., 180.}) {
            V3 d = w.breeze.direction = orientation(rad(bearing)).forward;
            for (double h : {60., 170., 460.}) {
                double ref = length(w.sample(base, {0, 0, 100 + h}, 0));
                for (int phase : {-1, 0, 1}) {
                    Point p{.25 * phase * wavelength, 0};
                    p.z = wave.ground(p) + h;
                    V3 expected =
                        (phase ? zenith * -phase : east) * (d.x * std::exp(-k * (h + 12.)));
                    V3 perturbation = (w.sample(wave, p, 0) / ref - d) / (amplitude * k);
                    double error = length(perturbation - expected);
                    sum += error * error;
                    peak = std::max(peak, error);
                    ++n;
                    if (bearing == 0) {
                        require(error < 1e-10, "ridge-parallel flow");
                    }
                }
            }
        }
    }
    double rms = std::sqrt(sum / n);
    std::printf("Neutral ridge transfer · %d tests · normalized rms %.4f, peak %.4f\n", n, rms,
                peak);
    require(rms < .045 && peak < .14, "potential flow transfer");
}

void modes() {
    atmosphere::Gusts gust;
    V3 energy{};
    double peak = 0, transverse = 0, shear = 0, frequency = 0;
    for (auto &m : gust.modes) {
        frequency = std::max(frequency, 300. * length(m.cycles) + 15. * std::abs(m.drift));
        for (V3 a : {m.sine, m.cosine}) {
            transverse = std::max(transverse, std::abs(dot(m.cycles, a)));
            energy += hadamard(a, a) * (.5 * 2.39 * 2.39);
            shear += a.x * a.z * (.5 * 2.39 * 2.39);
        }
    }
    for (int i = -32768; i <= 32768; ++i) {
        double x = i / 32768.;
        atmosphere::Pulse p(x);
        peak = std::max({peak, std::abs(p.sine - std::sin(2 * pi * x)),
                         std::abs(p.cosine - std::cos(2 * pi * x))});
    }
    std::printf(
        "Gust modes · %zu bytes · max |k·a| %.3g · pulse error %.3g · %.2f Hz upper bound\n",
        sizeof(gust), transverse, peak, frequency);
    require(frequency < Timeline::hz * .25, "four samples per period at 300 m/s");
    require(transverse < 1e-14 && peak < 4e-11, "transverse modes and phase reduction");
    require(length(energy - V3{2.39 * 2.39, 1.92 * 1.92, 1.25 * 1.25}) < 1e-12 &&
                std::abs(shear + 1.) < 1e-12,
            "component energy");
}

void packed() {
    atmosphere::Gusts gust;
    double bound = 0., error = 0.;
    for (auto &m : gust.modes) {
        bound = std::max(bound, std::abs(m.cycles.x) + std::abs(m.cycles.y) + std::abs(m.cycles.z) +
                                    std::abs(m.drift));
    }
    for (double scale : {1., 1.e6, 0x1p48, 0x1p52, -0x1p54}) {
        for (int i = 0; i < 128; ++i) {
            V3 p = V3{.34 + i * .0061, -.66 + i * .0007, .435} * scale;
            double distance = (.713 + .00055 * i) * scale;
            V3 scalar{};
            for (auto &m : gust.modes) {
                atmosphere::Pulse pulse(m.phase + dot(m.cycles, p) + m.drift * distance);
                scalar += m.sine * pulse.sine + m.cosine * pulse.cosine;
            }
            error = std::max(error, length(gust.sample(p, distance) - scalar));
        }
    }
    std::printf("Packed modes · phase coefficient bound %.3f · max scalar error %.3g\n", bound,
                error);
    require(bound < 1. && error < 1.e-13, "bounded phase and packed reduction");
}

void gustStatistics() {
    Wind w;
    Terrain sea;
    V3 d = w.breeze.direction, side = cross(zenith, d);
    V3 mean{}, second{};
    double shear = 0, transverse = 0;
    uint32_t seed = 11719;
    auto random = [&] {
        seed = 1664525u * seed + 1013904223u;
        return (seed + .5) / 4294967296.;
    };
    constexpr int n = 32768;
    for (int i = 0; i < n; ++i) {
        Point p{2000000. * random() - 1000000., 2000000. * random() - 1000000., 10.};
        double seconds = 75000. * random();
        V3 velocity = w.sample(sea, p, seconds);
        V3 u = velocity - d * w.breeze.speed;
        V3 frame{dot(u, d), dot(u, side), u.z};
        mean += frame;
        second += hadamard(frame, frame);
        shear += frame.x * frame.z;
        transverse += frame.y * frame.z;
        if (i % 128 == 0) {
            require(norm2(velocity - w.sample(sea, p, seconds)) == 0., "stateless replay");
            require(length(velocity - w.sample(sea, p + zenith * .0001, seconds + .00001)) < .0003,
                    "long-time continuity");
        }
    }
    double friction = .4 * w.breeze.speed / std::log(1. + 10. / .00002);
    mean *= 1. / (n * friction);
    second *= 1. / (n * friction * friction);
    V3 ratio{std::sqrt(second.x), std::sqrt(second.y), std::sqrt(second.z)};
    shear /= n * friction * friction;
    transverse /= n * friction * friction;
    std::printf("Gust σ/u* · %.3f %.3f %.3f · shear %.3f · lateral covariance %.3f\n", ratio.x,
                ratio.y, ratio.z, shear, transverse);
    require(length(mean) < .06 && length(ratio - V3{2.39, 1.92, 1.25}) < .06, "neutral turbulence");
    require(std::abs(shear + 1) < .07 && std::abs(transverse) < .07, "turbulent stress");
}

void column() {
    atmosphere::Thermal c{1200., 1., 1.5, 1200., .3, {.41, .18, 0}};
    double divergence = 0., flux = 0., profileError = 0.;
    for (double t : {.015, .03, .10, .25, .4, .65, .82, .9}) {
        double h = t * c.depth;
        double radius = .204 * c.depth * std::cbrt(t < .03 ? .01625 : t) * (1. - .25 * t);
        V3 centre = (zenith + c.tilt) * h;
        double positive = 0., net = 0.;
        // At this instant life equals one, so only shape and growth vary.
        double time = (.5 - c.phase) * c.period + h / 2.;
        constexpr int bins = 1024;
        for (int i = 0; i < bins; ++i) {
            double q = (i + .5) / bins;
            V3 p = centre + east * (radius * std::sqrt(q));
            double w = c.sample(p, time).z;
            positive += std::max(0., w);
            net += w;
            if (i % 7 == 0) {
                double d = 0.;
                for (V3 axis : {east, north, zenith}) {
                    constexpr double step = .001;
                    V3 diff = c.sample(p + axis * step, 17.) - c.sample(p - axis * step, 17.);
                    d += dot(axis, diff) / (2 * step);
                }
                divergence = std::max(divergence, std::abs(d));
            }
        }
        flux = std::max(flux, std::abs(net / bins));
        if (t >= .10 && t <= .65) {
            double reference = c.velocity * std::cbrt(t) * (1. - 1.1 * t);
            double mean = positive * (4. / bins);
            profileError = std::max(profileError, std::abs(mean - reference) / reference);
        }
    }
    std::printf("Thermal · max |div| %.3g/s · residual mean %.3g m/s · core error %.6f%%\n",
                divergence, flux, 100 * profileError);
    require(divergence < 1e-8 && flux < 1.e-6, "thermal mass balance");
    require(profileError < 4.e-6, "convective velocity profile");
}

void sunshine() {
    Terrain hill = plateau();
    for (int x = 0; x < hill.width; ++x) {
        hill.values[x] = uint16_t(16 * (128 + 100) + x * 2);
    }
    for (int y = 1; y < hill.height; ++y) {
        std::copy_n(hill.values.begin(), hill.width, hill.values.begin() + hill.width * y);
    }
    Wind w;
    w.breeze.speed = 0.;
    double lift = 0., sink = 0., total = 0.;
    for (int i = 0; i < 2048; ++i) {
        Point p{double(i - 1024) * 2.5, -280};
        p.z = hill.ground(p) + 360;
        V3 v = w.sample(hill, p, 130.);
        lift = std::max(lift, v.z);
        sink = std::min(sink, v.z);
        total += norm2(v);
        require(length(v - w.sample(hill, p + east * .0001, 130.00001)) < .00005,
                "thermal continuity");
    }
    std::printf("Sunlit slope at 360 m · lift %.3f · sink %.3f · rms %.3f m/s\n", lift, sink,
                std::sqrt(total / 2048.));
    require(lift > .8 && lift < 3. && sink < -.2, "sunlit lift and surrounding sink");
    w.sun = -zenith;
    require(norm2(w.sample(hill, {0, 0, 500}, 20.)) == 0., "no night-time convection");
    w.sun = zenith;
    require(norm2(w.sample(Terrain{}, {0, 0, 500}, 20.)) == 0., "no oceanic convection");
}

void flight() {
    Terrain wall = ridge();
    Wind w;
    w.breeze.direction = east;
    Point start{-1200, 0, 235};
    constexpr double epoch = 73482.5;
    auto run = [&](int hz) {
        Airframe a = launch(start, rad(90), 0, 0, Trim::cruiseSpeed, w.sample(wall, start, epoch));
        double dt = 1. / hz;
        double minAGL = start.z, change = 0.;
        for (int i = 0; i < 18 * hz; ++i) {
            V3 air = w.sample(wall, a.location + a.velocity * (.5 * dt), epoch + (i + .5) * dt);
            integrate(a, {}, air, dt);
            minAGL = std::min(minAGL, a.location.z - wall.ground(a.location));
            change = std::max(change, std::abs(a.load - 1.));
            require(norm2(a.wind - air) == 0., "air-relative force integration");
        }
        require(minAGL > 25. && minAGL < 85., "ridge crossing");
        require(change > .01 && change < .55, "gust response");
        return a;
    };
    auto a = run(Timeline::hz), b = run(Timeline::hz), reference = run(4 * Timeline::hz);
    require(norm2(a.location - b.location) == 0. && norm2(a.velocity - b.velocity) == 0. &&
                norm2(a.pose.v - b.pose.v) == 0. && a.pose.w == b.pose.w,
            "fixed-tick replay");
    double drift = length(a.location - reference.location);
    double error = deg(length((a.pose.inverse() * reference.pose).vector()));
    std::printf("Wyvern over ridge · 18 s · 240 vs 960 Hz · %.4f m, %.5f°\n", drift, error);
    require(drift < .5 && error < .1, "convergence to shorter integration steps");
}

template <class F> void measure(const char *label, F operation) {
    constexpr int blocks = 480, count = 96;
    std::array<double, blocks> ns{};
    V3 sum{};
    double mean = 0.;
    for (int b = -24; b < blocks; ++b) {
        auto start = std::chrono::steady_clock::now();
        for (int j = 0; j < count; ++j) {
            sum += operation((b + 24) * count + j);
        }
        auto finish = std::chrono::steady_clock::now();
        if (b >= 0) {
            ns[b] = std::chrono::duration<double>(finish - start).count() * 1e9 / count;
            mean += ns[b] / blocks;
        }
    }
    std::sort(ns.begin(), ns.end());
    std::printf("%-26s ns · mean %7.1f · median %7.1f · p95 %7.1f · p99 %7.1f · check %.7g\n",
                label, mean, ns[blocks / 2], ns[blocks * 95 / 100], ns[blocks * 99 / 100], sum.z);
}

void bench() {
    Terrain t;
    t.loadFjord();
    constexpr double dt = Timeline::step;
    Wind full, steady, night, off;
    off.strength = 0.;
    steady.turbulence = 0.;
    night.sun = -zenith;
    constexpr int count = 30000;
    std::vector<Point> low(count);
    for (int i = 0; i < count; ++i) {
        low[i] = Point{-8000, 6000, 0} + V3{.5, .15, 0} * i;
        low[i].z = t.ground(low[i]) + 60.;
    }
    auto path = [&](const char *name, Wind w, V3 change) {
        measure(name, [&](int i) { return w.sample(t, low[i % count] + change, i * dt); });
    };
    auto sea = [&](const char *name, Wind w) {
        measure(name,
                [&](int i) { return w.sample(t, {30000 + .5 * i, 30000 + .15 * i, 10.}, i * dt); });
    };
    path("disabled", off, {});
    sea("open sea mean", steady);
    sea("open sea + gust", full);
    path("terrain mean", steady, {});
    path("terrain + gust + wake", night, {});
    path("terrain + all", full, {});
    path("terrain + all, 3 km", full, {0, 0, 2940});
    auto flightTime = [&](const char *label, Wind w) {
        Point start{-3330, 9190, 90};
        Airframe a =
            launch(start, rad(159.2), 0, rad(-21.1), Trim::cruiseSpeed, w.sample(t, start, 0.));
        Airframe first = a;
        measure(label, [&](int i) {
            int k = i % (Timeline::hz * 24);
            if (!k) {
                a = first;
            }
            V3 air = w.sample(t, a.location + a.velocity * (.5 * dt), (k + .5) * dt);
            integrate(a, {}, air, dt);
            return a.velocity;
        });
    };
    flightTime("Wyvern + wind disabled", off);
    flightTime("Wyvern + all", full);
    std::printf("Memory · Wind %zu B · modes %zu B · Airframe %zu B\n", sizeof(Wind),
                sizeof(atmosphere::Gusts), sizeof(Airframe));
}
} // namespace

int main(int argc, char **) {
    profiles();
    shelter();
    translation();
    potentialFlow();
    recirculation();
    modes();
    packed();
    gustStatistics();
    column();
    sunshine();
    flight();
    if (argc > 1) {
        bench();
    }
}
