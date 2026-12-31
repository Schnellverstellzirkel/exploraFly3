#include "optics.hpp"
#include <cstdio>

using namespace fly;

namespace {
V3 previousPixel(Reprojection m, double x, double y, double depth) {
    auto h = [&](F4 v) {
        return double(v.x * float(x) + v.y * float(y) + v.z + v.w * float(1. / depth));
    };
    return {h(m.x) / h(m.z), h(m.y) / h(m.z), depth * h(m.z)};
}

bool checkVision() {
    double pupil = Autofocus::pupilMM(1473.);
    double field = Autofocus::eyeScale(12., 1080);
    printf("Observer pupil at 1473 cd/m² %.3f mm, reference %.3f px/D\n", pupil, field);
    if (std::abs(pupil - 2.39) > .1 || pupil >= Autofocus::pupilMM(75.) ||
        pupil <= Autofocus::pupilMM(10000.) || field < 1.4 || field > 1.8 ||
        Autofocus::eyeScale(12., 2160) != 2. * field || Autofocus::eyeScale(12., 0) != 0.) {
        return false;
    }
    // At 124° horizontal the scene minifies each blur disc. A one-degree
    // crop may magnify a dial but cannot exceed the display's angular scale.
    constexpr double aspect = 16. / 9.;
    const double slope = std::tan(.5 * actionFov(aspect, rad(124)));
    const double wide = Autofocus::eyeScale(12., 1080, slope);
    if (std::abs(wide / field - std::tan(rad(22.5)) / slope) > 1e-10 ||
        Autofocus::eyeScale(12., 1080, std::tan(rad(.5)) / aspect) != field) {
        return false;
    }
    SkyFrame day{};
    day.sun.z = 1;
    day.direct = pack(V3{1, .982, .965} * (100000. / 133100.));
    Sensor eye{.automatic = true};
    MeterProfile profile{.vision = true};
    LightMeter meter;
    auto read = [&](unsigned cabin, unsigned shade, double dt) {
        LightMeter::Histogram view{};
        view[44] = (2048 - cabin) * 1024;
        view[64 + shade] = cabin * 1024;
        return meter.advance(day, eye, &view, dt, true, profile).gain;
    };
    double neutral = read(0, 44, -1);
    auto integration = meter.advance(day, eye, nullptr, -1., true, profile);
    auto measured = meter.advance(day, {.automatic = true, .shutter = .00031}, nullptr, -1.,
                                  true, profile);
    if (integration.shutter != .0125 || measured.shutter != .00031 ||
        std::abs(integration.gain - measured.gain) > 1.e-10) {
        return false;
    }
    // The cockpit is an object in the field. Merely relabelling a pixel
    // must not change its brightness weight, even at 50 or 75% coverage.
    double previous = neutral;
    for (unsigned n = 0; n <= 2048; n++) {
        if (read(n, 44, -1) != neutral) {
            return false;
        }
        double gain = read(n, 17, -1);
        if (gain < previous || gain > previous * 1.001 || gain >= neutral * std::exp2(2.5)) {
            return false;
        }
        previous = gain;
    }
    const double shade = previous;
    for (int rate : {24, 60, 120, 240, 1000}) {
        for (bool out : {false, true}) {
            const double from = read(out ? 2048 : 0, 17, -1);
            const double to = out ? neutral : shade;
            for (int i = 1; i <= rate; ++i) {
                double t = double(i) / rate;
                double actual = read(out ? 0 : 2048, 17, 1. / rate);
                double remain = .8 * std::exp(-t / (out ? .08 : .045)) + .2 * std::exp(-t / .50);
                if (std::abs(std::log2(actual / to) - remain * std::log2(from / to)) > 1.e-10) {
                    return false;
                }
            }
        }
    }
    printf("Photopic gain %.3f to %.3f · all 2049 airframe fractions · 24–1000 Hz\n", neutral,
           shade);
    auto swing = [&](int degrees) {
        Camera camera{};
        camera.verticalFov = actionFov(aspect, rad(degrees));
        day.lens = camera.lens(aspect);
        const double light = read(2048, 56, -1.);
        return std::log2(read(2048, 17, -1.) / light);
    };
    const double full = swing(124), crop = swing(22), tele = swing(1);
    printf("Observer bright-to-dark step at 124°, 22°, 1° · %.4f, %.4f, %.4f EV\n", full,
           crop, tele);
    if (!(full > crop && crop > tele && tele > 0. && tele < .04 && crop < 1.)) {
        return false;
    }
    // Suppressing gain changes during zoom must not suppress a change to
    // the incident light itself.
    const double before = read(0, 44, -1.);
    day.direct = pack(day.direct.xyz() * .25);
    if (std::abs(read(0, 44, -1.) / before - 4.) > 1e-8) {
        return false;
    }
    return true;
}

bool checkExposure() {
    // At 100 klux the incident exposure at ISO 100 and f/2.8 is 196 μs.
    SkyFrame day{};
    day.sun.z = 1;
    day.direct = pack(V3{1, .982, .965} * (100000. / 133100.));
    day.ambient.w = 12;
    LightMeter meter;
    auto manual = meter.advance(day, {}, nullptr, -1);
    auto dimmer = meter.advance(day, {.compensation = -1}, nullptr, -1);
    if (manual.gain != 12 || dimmer.gain != 6 || dimmer.shutter != manual.shutter / 2) {
        return false;
    }
    Sensor camera{.automatic = true};
    auto base = meter.advance(day, camera, nullptr, -1);
    if (std::abs(base.shutter - .000196) > 1e-10 || std::abs(base.iso - 100.) > 1e-8 ||
        base.transmission != 1) {
        return false;
    }
    Sensor video{.automatic = true, .shutter = 1. / 120};
    auto nd = meter.advance(day, video, nullptr, -1);
    if (std::abs(nd.gain - base.gain) > 1e-10 || nd.shutter != video.shutter ||
        std::abs(nd.transmission * video.shutter - base.shutter) > 1e-10) {
        return false;
    }

    // Reject isolated glints. The incident meter then covers shadows
    // and snow without forcing either back to middle grey.
    auto metered = [&](int bin, int outliers = 0) {
        LightMeter::Histogram histogram{};
        histogram[bin] = (2048 - outliers) * 1024;
        histogram[63] += outliers * 1024;
        return meter.advance(day, camera, &histogram, -1).gain;
    };
    double neutral = metered(44, 10), dark = metered(0), white = metered(54);
    double bright = metered(44, 1024);
    if (std::abs(neutral - base.gain) > 1e-8 || std::abs(dark / neutral - 8.) > 1e-8 ||
        white >= neutral || white < .5 * neutral ||
        std::abs(bright / neutral - 1. / (8000 * base.shutter)) > 1e-8) {
        return false;
    }
    // At 3:1 coverage an opaque, dark instrument panel drops out of
    // the forward reading. Looking down reverses the priority. An
    // external mount always uses the combined histogram.
    auto reading = [&](unsigned panel, bool pilot, bool combine = false) {
        LightMeter::Histogram view{};
        view[44] = (2048 - panel) * 1024;
        view[combine ? 12 : 64 + 12] = panel * 1024;
        return meter.advance(day, camera, &view, -1, pilot);
    };
    for (unsigned n : {0u, 410u, 512u, 768u, 1024u, 1280u, 1536u, 1638u, 2048u}) {
        auto current = reading(n, true);
        auto outside = reading(n, false);
        auto full = reading(n, false, true);
        double t = std::min(1., std::abs(double(n) - 1024.) / 512.);
        double w = t * t * (3. - 2. * t);
        double target = std::lerp(std::log2(full.gain / neutral), n > 1024 ? 3. : 0., w);
        if (outside.gain != full.gain || outside.compression != full.compression ||
            std::abs(std::log2(current.gain / neutral) - target) > 1e-8 ||
            std::abs(current.compression - full.compression * (1. - w)) > 1.e-6) {
            return false;
        }
    }
    // A calibrated fixed-focus rig uses its incident gain and applies
    // weighted corrections in stops. A dark cockpit does not pull the
    // exterior exposure until it takes over the view.
    MeterProfile profile{.key = .436, .weight = .6, .fixedFocus = true};
    Sensor rig{.automatic = true, .shutter = .00031, .glasses = true};
    LightMeter::Histogram view{};
    for (unsigned cabin : {0u, 860u, 1024u, 1536u, 2048u}) {
        view[48] = (2048 - cabin) * 1024;
        view[64 + 40] = cabin * 1024;
        auto measured = meter.advance(day, rig, &view, -1, true, profile);
        double t = std::clamp((cabin / 2048. - .46) / .20, 0., 1.);
        double shift = std::lerp(.6, -.6, t * t * (3 - 2 * t));
        if (std::abs(std::log2(measured.gain / 12.) + shift) > 1e-8 ||
            std::abs(meter.reference * profile.key - 12.) > 1e-8 ||
            measured.shutter != rig.shutter) {
            return false;
        }
    }

    // Broad shade and bright daylight need compression. A uniform
    // night exposure cannot invoke it by light level alone.
    LightMeter::Histogram lit{}, uniform{};
    uniform[4] = 2048 * 1024;
    lit[12] = 1024 * 1024;
    lit[54] = 1024 * 1024;
    auto before = meter.advance(day, camera, &uniform, -1, true);
    auto after = meter.advance(day, camera, &lit, -1, true);
    if (before.compression != 0 || after.compression < .45f || after.compression > 2.f / 3.f) {
        return false;
    }
    auto replay = meter.advance(day, {.compression = after.compression}, nullptr, -1);
    if (replay.compression != after.compression) {
        return false;
    }
    for (int hz : {24, 60, 120, 240, 1000}) {
        meter.advance(day, camera, &uniform, -1, true);
        float current = 0;
        for (int i = 0; i < hz / 2; ++i) {
            float next = meter.advance(day, camera, &lit, 1. / hz, true).compression;
            if (next < current || next > after.compression) {
                return false;
            }
            current = next;
        }
        if (std::abs(current - after.compression * (1. - std::exp(-.5 * 7.5))) > 1.e-6) {
            return false;
        }
    }

    // The piecewise closed form should be independent of refresh rate.
    auto response = [&](int hz) {
        auto logGain = [&](int stops, double dt) {
            SkyFrame sample = day;
            sample.direct = pack(day.direct.xyz() * std::exp2(-stops));
            return std::log2(meter.advance(sample, camera, nullptr, dt).gain / base.gain);
        };
        double previous = logGain(0, -1);
        for (int i = 0; i < hz * 2; ++i) {
            double current = logGain(4, 1. / hz);
            if (current + 1e-8 < previous || current > 4.000001) {
                return -100.;
            }
            previous = current;
        }
        return previous;
    };
    double expected = 4 - std::exp(-1.);
    for (int hz : {24, 30, 60, 75, 120, 144, 240, 360, 500, 1000}) {
        if (std::abs(response(hz) - expected) > 1e-10) {
            return false;
        }
        SkyFrame shade = day;
        shade.direct = pack(day.direct.xyz() * .5);
        auto pilot = [&](const SkyFrame &from, const SkyFrame &to, double duration) {
            double gain = meter.advance(from, camera, nullptr, -1, true).gain;
            int n = int(std::ceil(duration * hz));
            for (int i = 0; i < n; ++i) {
                gain = meter.advance(to, camera, nullptr, duration / n, true).gain;
            }
            return std::log2(gain / base.gain);
        };
        if (std::abs(pilot(day, shade, .5) - (1 - std::exp(-1.75) / 3)) > 1.e-10 ||
            std::abs(pilot(shade, day, .2) - std::exp(-2.)) > 1.e-10) {
            return false;
        }
    }
    auto night = meter.advance({}, camera, nullptr, -1);
    if (night.shutter != 1. / 60 || std::abs(night.iso - 51200) > 1e-8 ||
        !std::isfinite(night.gain)) {
        return false;
    }
    auto adapt = meter.advance(day, camera, nullptr, .01);
    if (!(adapt.gain < night.gain)) {
        return false;
    }
    printf("At 100 klux, ISO %.0f, %.3f μs, gain %.3f. A four-stop step changed %.6f EV in "
           "two seconds at 24–1000 Hz\n",
           base.iso, base.shutter * 1e6, base.gain, expected);
    return true;
}

bool checkAutofocus() {
    // CoC scale must guard zero/invalid inputs, scale linearly with viewport height,
    // grow strongly when zooming in (narrowing FOV -> longer focal length), and remain
    // physically bounded at extreme telephoto zoom.
    if (Autofocus::cocScale(0., 1080) != 0. || Autofocus::cocScale(.5, 0) != 0.) {
        return false;
    }
    const double wide = Autofocus::cocScale(std::tan(rad(93.2) * .5), 1080);
    const double chase = Autofocus::cocScale(std::tan(rad(44.5) * .5), 1080);
    const double mid = Autofocus::cocScale(std::tan(rad(37.8) * .5), 1080);
    const double tele = Autofocus::cocScale(std::tan(rad(11.3) * .5), 1080);
    const double wide2160 = Autofocus::cocScale(std::tan(rad(93.2) * .5), 2160);
    if (!(wide > 1.5 && wide < 4. && chase > wide * 2. && mid > chase && tele > mid * 5.) ||
        std::abs(wide2160 - 2. * wide) > 1e-12) {
        return false;
    }
    // Chase aircraft at 17.4 m vs infinity must stay cleanly inside the bypass deadzone.
    if (chase * (1. / 17.4) > 0.65) {
        return false;
    }
    // Headrest at 0.20 m (5 D) in wide cockpit must produce substantial bokeh (> 10 px @ 1080p).
    if (wide * 5. < 10.) {
        return false;
    }

    // Refresh-rate-independent exponential lens-motor damping across 24..1000 Hz.
    constexpr double tau = 0.16;
    const double expectedStep = 1.35 * (1. - std::exp(-.32 / tau));
    for (int hz : {24, 60, 120, 144, 240, 1000}) {
        Autofocus af;
        // First valid reading after reset snaps immediately (camera cut / warm-up).
        if (af.advance(0., true, .01, wide) != 0.) {
            return false;
        }
        double current = 0.;
        int steps = int(std::llround(.32 * hz));
        for (int i = 0; i < steps; ++i) {
            double next = af.advance(1.35, true, .32 / steps, wide);
            if (next < current - 1e-12 || next > 1.350001) {
                return false;
            }
            current = next;
        }
        if (std::abs(current - expectedStep) > 1e-9) {
            return false;
        }
    }

    // Anti-hunting deadband ignores tiny jitter, while prime/snap locks immediately.
    Autofocus af;
    af.advance(1.25, true, .01, mid, true);
    if (std::abs(af.focusDiopter - 1.25) > 1e-12) {
        return false;
    }
    af.advance(1.26, true, .016, mid); // inside 0.025 D deadband
    if (std::abs(af.targetDiopter - 1.25) > 1e-12) {
        return false;
    }
    af.advance(4.8, true, 0., wide, true); // prime snap at fixed clock
    if (std::abs(af.focusDiopter - 4.8) > 1e-12) {
        return false;
    }
    af.reset();
    if (af.focusDiopter != 0. || !af.snapping) {
        return false;
    }
    printf("Autofocus · wide %.2f chase %.2f mid %.2f tele %.1f px/D · 0.32 s rack %.5f D "
           "(24–1000 Hz invariant)\n",
           wide, chase, mid, tele, expectedStep);
    return true;
}
} // namespace

int main() {
    if (!checkVision() || !checkExposure()) {
        return 10;
    }
    if (!checkAutofocus()) {
        return 11;
    }
    // A digitally rectified camera has the selected field between edge rays
    // and maps all parallel horizontal edges to one vanishing point.
    for (double aspect : {.75, 4. / 3., 16. / 9., 21. / 9.}) {
        for (double horizontal : {rad(68), rad(73), rad(87), rad(92)}) {
            Camera mount{
                {}, orientation(rad(29), rad(-12), rad(14)), actionFov(aspect, horizontal)};
            auto lens = mount.lens(aspect);
            double measured = std::acos(dot(lens.ray(-1, 0), lens.ray(1, 0)));
            if (std::abs(measured - horizontal) > 5e-7) {
                return 8;
            }
            V3 line = mount.axes.world({-.3, 1, .25});
            double y = lens.project(line).y;
            if (std::abs(lens.project(line + mount.axes.right).y - y) > 5e-7) {
                return 9;
            }
        }
    }
    Sampling samples;
    VkExtent2D size{1920, 1080};
    Camera a;
    auto advance = [&](Camera c, double time = .02, AirView craft = {}) {
        return samples.advance(size, c, craft, {}, time);
    };
    auto centred = [&](Camera c) {
        return c.offsetX == 0 && c.offsetY == 0 && samples.data.filter.z == 1;
    };
    if (!centred(advance(a))) {
        return 1;
    }
    double totalX = 0, totalY = 0;
    int seenX = 0, seenY = 0;
    for (int i = 0; i < 8; i++) {
        Camera c = advance(a);
        float x = samples.data.filter.x;
        float y = samples.data.filter.y;
        if (std::abs(x - c.offsetX * size.width * .5) > 1e-14 ||
            std::abs(y - c.offsetY * size.height * .5) > 1e-14 || std::abs(x) >= .5 ||
            std::abs(y) >= .5 || samples.data.filter.z != 1.f / std::min(8, i + 2)) {
            return 2;
        }
        seenX |= 1 << int(8 * (x + .5));
        seenY |= 1 << int(8 * (y + .5));
        totalX += x;
        totalY += y;
        auto lens = c.lens(16. / 9);
        V3 ray = lens.ray(.87, -.69);
        V3 ndc = lens.project(ray);
        if (std::abs(ndc.x - .87) > 1e-6 || std::abs(ndc.y + .69) > 1e-6) {
            return 3;
        }
    }
    if (seenX != 255 || seenY != 255 || totalX != 0 || totalY != 0) {
        return 4;
    }
    Camera jump = a;
    jump.eye.x += 115;
    if (!centred(advance(jump)) || !centred(advance(jump, 1.)) || !centred(advance(jump, 0)) ||
        !centred(advance(jump, .01, {.visible = true}))) {
        return 5;
    }
    samples.reset();
    if (!centred(advance(a))) {
        return 6;
    }

    // Independent world-space reference, crossing the poles with an origin
    // thousands of kilometres from zero. Exercise both chase and cockpit ranges.
    double worst = 0, worstDepth = 0, nearby = 0, distant = 0, moderate = 0;
    int cases = 0;
    for (auto extent : {VkExtent2D{718, 1280}, VkExtent2D{1920, 1080}, VkExtent2D{3840, 2160}}) {
        for (int i = 0; i < 91; i++) {
            Camera old{{-6.37e6, 2.16e6, 103.},
                       orientation(rad(17 * i), rad(2 * i - 90), rad(-13 * i)),
                       rad(47 + (i % 43))};
            Camera current{old.eye + V3{.31, .27, -.015},
                           orientation(rad(17 * i + .19), rad(2 * i - 90.2), rad(-13 * i - .37)),
                           old.verticalFov + .002};
            AirView body{true, false, old.eye + old.axes.forward * 19,
                         orientation(rad(14 * i), rad(i), rad(-8 * i))};
            AirView moved{true, false, current.eye + current.axes.forward * 19,
                          orientation(rad(14 * i + .18), rad(i - .2), rad(-8 * i - .32))};
            double hx = extent.width * .5, hy = extent.height * .5;
            samples.reset();
            samples.advance(extent, old, body, {}, .12);
            samples.advance(extent, current, moved, {}, .124);
            for (double d : {.173, .735, 3.54, 10.321, 25.733, 79.70, 1405.52, 34171.}) {
                for (double u : {.5, hx + .5, 2 * hx - .5}) {
                    for (double v : {.5, hy + .5, 2 * hy - .5}) {
                        double step = std::tan(current.verticalFov * .5) / hy;
                        Point p = current.eye +
                                  current.axes.world({(u - hx) * step * d, d, (hy - v) * step * d});
                        for (int rig : {0, 1}) {
                            Point previous =
                                rig ? body.centre +
                                          body.axes.world(moved.axes.local(p - moved.centre))
                                    : p;
                            V3 q = old.axes.local(previous - old.eye);
                            if (q.y < .05) {
                                continue;
                            }
                            double scale = hy / (q.y * std::tan(old.verticalFov * .5));
                            double x = hx + q.x * scale, y = hy - q.z * scale;
                            if (x < 0 || y < 0 || x >= 2 * hx || y >= 2 * hy) {
                                continue;
                            }
                            V3 approx = previousPixel(rig ? samples.data.body : samples.data.world,
                                                      u, v, d);
                            worst = std::max(worst, std::hypot(approx.x - x, approx.y - y));
                            worstDepth = std::max(worstDepth, std::abs(approx.z / q.y - 1));
                            // One sign, five exponent and ten stored mantissa bits in HDR alpha.
                            double quantum = std::ldexp(1., std::ilogb(d) - 10);
                            double encoded = std::round(d / quantum) * quantum;
                            V3 reduced = previousPixel(rig ? samples.data.body : samples.data.world,
                                                       u, v, encoded);
                            auto &bound = d < 10 ? nearby : distant;
                            bound = std::max(bound, std::hypot(reduced.x - x, reduced.y - y));
                            if (std::hypot(x - u, y - v) <= 96) {
                                moderate =
                                    std::max(moderate, std::hypot(reduced.x - x, reduced.y - y));
                            }
                            cases++;
                        }
                    }
                }
            }
        }
    }
    printf("%d world and aircraft reprojections, max %.6f px, axial relative error %.3g\n", cases,
           worst, worstDepth);
    printf("After FP16 depth quantization, max %.6f px below 10 metres and %.6f px beyond\n",
           nearby, distant);
    printf("At most 96 px apparent motion, max %.6f px with FP16 axial depth\n", moderate);
    return moderate < .1 && distant < .02 && cases > 10000 && worst < .004 && worstDepth < 1e-6 ? 0
                                                                                                : 7;
}
