#include "buffer_dependency.hpp"
#include "optics.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace fly {
namespace {
// Only the landscape and the airframe need rigid motion. Compose their
// current-to-previous transforms once in double precision near the eye.
Reprojection mapping(VkExtent2D size, const Camera &now, const Camera &previous,
                     const AirView *body = nullptr, const AirView *oldBody = nullptr) {
    double x = size.width * .5, y = size.height * .5;
    double step = std::tan(now.verticalFov * .5) / y;
    double focal = y / std::tan(previous.verticalFov * .5);
    auto rotate = [&](V3 v) { return body ? oldBody->axes.world(body->axes.local(v)) : v; };
    V3 dx = rotate(now.axes.right) * step;
    V3 dy = rotate(now.axes.up) * -step;
    V3 centre = rotate(now.axes.forward) - dx * x - dy * y;
    V3 shift = body ? oldBody->centre - previous.eye - rotate(body->centre - now.eye)
                    : now.eye - previous.eye;
    auto row = [&](V3 axis) {
        return pack({dot(axis, dx), dot(axis, dy), dot(axis, centre)}, dot(axis, shift));
    };
    const auto &a = previous.axes;
    return {row(a.forward * x + a.right * focal), row(a.forward * y - a.up * focal),
            row(a.forward)};
}

struct MeterPacket {
    LightMeter::Histogram histogram;
    float afDiopter;
    float afWeight;
    float afRawMean;
    float afAnchor;
};

static_assert(sizeof(MeterPacket) == 528);

struct DofUniform {
    F4 lens; // x: focusDiopter, y: cocScalePx, z: maxCocPx, w: cutFlag
    F4 tone; // x: exposure, y: compression, z: deadzonePx, w: tileCapacity
    uint32_t dimsX, dimsY, tilesX, tilesY;
    uint32_t halfW, halfH, halfScale, halfCapacity;
    F4 observer; // scene slope/px, central display degrees/px, 5 mm pupil px/D
};

static_assert(sizeof(DofUniform) == 80);

// 16x16 tiles up to 8192x8192. Two CoC planes and the visual adaptation moments.
constexpr uint32_t dofMaxTileSide = 512;
constexpr uint32_t dofTileCapacity = dofMaxTileSide * dofMaxTileSide;
constexpr VkDeviceSize dofTileBytes = VkDeviceSize(dofTileCapacity) * 3 * sizeof(uint32_t);
constexpr double displaySlope = .4142135623730950488; // tan(45 degrees / 2)
// Half-res prefilter/bg/fg planes sized for up to 4K (1920x1080 half-res = 2.07M texels).
// Resolutions above 4K seamlessly step to 1/4-res within the exact same static allocation.
constexpr uint32_t dofHalfCapacity = 2048 * 1152;
constexpr VkDeviceSize dofHalfPlaneBytes = VkDeviceSize(dofHalfCapacity) * 8;
constexpr VkDeviceSize dofHalfTotalBytes = dofHalfPlaneBytes * 3;
constexpr float dofDeadzonePx = 0.65f;

VkImageMemoryBarrier2 imageBarrier(Image &img, Use next) {
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = img.use.stage;
    b.srcAccessMask = img.use.access;
    b.dstStageMask = next.stage;
    b.dstAccessMask = next.access;
    b.oldLayout = img.use.layout;
    b.newLayout = next.layout;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img.handle;
    b.subresourceRange = img.range;
    img.use = next;
    return b;
}
} // namespace

double Autofocus::cocScale(double tanHalfFovY, uint32_t height) {
    if (!(tanHalfFovY > 1e-4) || !height) {
        return 0.;
    }
    // Full-frame 35mm vertical sensor height (24 mm) at f/2.8 (matching the exposure meter).
    // Smooth entrance-pupil floor (8.0 mm) preserves strong close headrest bokeh (0.20-0.28 m)
    // on ultra-wide 124 deg cockpit views without over-blurring the 0.72 m instrument panel,
    // while a smooth 55 mm front-objective ceiling keeps extreme telephoto zoom bounded.
    constexpr double sensorH = 0.024;
    constexpr double fNumber = 2.8;
    constexpr double minPupil = 0.0080;
    constexpr double maxPupil = 0.055;
    constexpr double knee = 0.0012;
    const double focalM = 0.5 * sensorH / tanHalfFovY;
    const double rawPupil = focalM / fNumber;
    const double diff = rawPupil - minPupil;
    const double floored = 0.5 * (rawPupil + minPupil + std::sqrt(diff * diff + knee * knee));
    const double pupil = floored / std::sqrt(1. + (floored / maxPupil) * (floored / maxPupil));
    const double focalPx = 0.5 * double(height) / tanHalfFovY;
    return focalPx * 0.5 * pupil;
}

float Autofocus::maxCoc(uint32_t height) {
    // 24 px radius at 1080p, scaled linearly with viewport height and capped to stay within
    // the 2-tile (32 px) dilation reach minus the 1-px post-filter apron.
    return float(std::clamp(double(height) * (24. / 1080.), 8., 30.));
}

double Autofocus::advance(double measuredDiopter, bool valid, double dt, double scalePx,
                          bool snapNow) {
    constexpr double maxDiopter = 6.5; // ~15.4 cm minimum focus distance
    constexpr double tau = 0.16;       // physical lens focus-motor time constant (s)
    if (valid && std::isfinite(measuredDiopter)) {
        const double clamped = std::clamp(measuredDiopter, 0., maxDiopter);
        const double deadband = std::max(0.012, 0.25 / std::max(1., scalePx));
        if (snapNow || snapping || dt < 0. || std::abs(clamped - targetDiopter) > deadband) {
            targetDiopter = clamped;
        }
        if (snapNow || snapping || dt < 0.) {
            focusDiopter = targetDiopter;
            snapping = false;
            return focusDiopter;
        }
    } else if (dt < 0.) {
        focusDiopter = targetDiopter = 0.;
        snapping = true;
        return focusDiopter;
    }
    if (dt > 0. && dt <= .15) {
        focusDiopter += (targetDiopter - focusDiopter) * (1. - std::exp(-dt / tau));
    }
    return focusDiopter;
}

Camera Sampling::advance(VkExtent2D size, Camera camera, const AirView &craft, Light light,
                         double time) {
    // Cuts, replays, view changes and teleports start on a centred sample.
    if (time < seconds || time - seconds > .15 || norm2(camera.eye - previous.eye) > 96 * 96 ||
        dot(camera.axes.forward, previous.axes.forward) < .94 ||
        dot(camera.axes.up, previous.axes.up) < .94 ||
        std::abs(camera.verticalFov - previous.verticalFov) > rad(10) ||
        craft.visible != aircraft.visible || craft.cockpit != aircraft.cockpit ||
        norm2(light.sun - sun) > .0004) {
        reset();
    }
    // Eight rooks ordered for short exponential histories. See research/optics.
    static constexpr int offsets[][2] = {{-7, -3}, {1, 3},   {5, -5}, {-3, -1},
                                         {3, 7},   {-1, -7}, {-5, 5}, {7, 1}};
    float dx = 0, dy = 0;
    if (count) {
        dx = offsets[phase][0] / 16.f;
        dy = offsets[phase][1] / 16.f;
        phase = (phase + 1) & 7;
        data.world = mapping(size, camera, previous);
        data.body = craft.visible ? mapping(size, camera, previous, &craft, &aircraft) : data.world;
    }
    count = std::min(count + 1, 8u);
    data.filter = {dx, dy, 1.f / count, float(light.exposure)};
    previous = camera;
    aircraft = craft;
    seconds = time;
    sun = light.sun;
    camera.offsetX = 2. * dx / size.width;
    camera.offsetY = 2. * dy / size.height;
    return camera;
}

namespace {
// IES extraterrestrial solar illuminance, with the RGB solar tint in sky.cpp.
constexpr V3 luma{.2126, .7152, .0722};
constexpr double solar = 133100. / dot(luma, {1, .982, .965});
constexpr double aperture2 = 2.8 * 2.8, shortest = 1. / 8000, longest = 1. / 60;
constexpr double saturation = 1.2, reflected = 12.5, incident = 250.;
constexpr double meterGrey = reflected / (100. * saturation);
// Preserve the established Light::exposure units, with 18% display-linear
// grey at 0.18/(1−0.18) in exposed scene units.
constexpr double scale = (.18 / .82) / meterGrey;
constexpr double atBaseISO = solar * scale / (saturation * aperture2);

struct Correction {
    double shift{}, compression{};
};

Correction correction(const uint32_t *samples, double mass, MeterProfile profile) {
    // The geometric mean over the central 80% estimates the reflected
    // meter shift from incident light. The broad highlight estimate
    // ignores the top 0.5%, including the solar disc and sparse glints.
    const double cuts[] = {mass * .005, mass * .04, mass * .10,
                           mass * .90,  mass * .96, mass * .995};
    // Integrate the histogram once. Only six boundary samples need a
    // floating-point fraction. Total mass times 63 fits in 27 bits.
    double prefix[6]{};
    unsigned seen = 0, total = 0, k = 0;
    for (unsigned i = 0; i < 64 && k < 6; ++i) {
        unsigned next = seen + samples[i];
        while (k < 6 && next >= cuts[k]) {
            prefix[k] = total + i * (cuts[k] - seen);
            ++k;
        }
        seen = next;
        total += samples[i] * i;
    }
    double dark = (prefix[1] - prefix[0]) * (.25 / (mass * .035)) - 11;
    double middle = (prefix[3] - prefix[2]) * (.25 / (mass * .8)) - 11;
    if (profile.key > 0) {
        return {std::clamp(middle * profile.weight, -1.5, 1.5), 0.};
    }
    double bright = (prefix[5] - prefix[4]) * (.25 / (mass * .035)) - 11;
    // Three estimates of the same illumination, in stops relative to the
    // incident meter. The brightest diffuse surfaces might be 90% white
    // under that light. Neither the sky nor the foreground must be neutral.
    double white = bright - std::log2(.90 * incident / (pi * reflected));
    double first = std::min({0., middle, white}), last = std::max({0., middle, white});
    double centre = (middle + white) - first - last;
    // Exact minimizer of three Huber losses with a one-stop transition.
    // The two active bounds occur when either outer residual reaches ±1.
    double lo = std::min(centre, .5 * (centre + last - 1));
    double hi = std::max(centre, .5 * (centre + first + 1));
    double shift = std::clamp((middle + white) / 3., lo, hi);
    shift = std::clamp(shift, std::min(0., middle), std::max(0., middle));
    double ceiling = bright - std::log2(.8 / meterGrey);
    shift = std::clamp(std::max(shift, ceiling), -3., 2.);
    // Fit shadows after protecting the highlights. A diffuse 2% shade
    // and 10% low-key scene set the target. A narrow, dark histogram
    // needs ordinary exposure, with no compression.
    constexpr double card = pi * reflected / incident;
    const double pivot = .5 * std::log2(.90 / card);
    auto amount = [&](double value, double reflectance) {
        return (std::log2(reflectance / card) - value) / std::max(.01, pivot - value);
    };
    double strength = std::max(amount(dark - shift, .02), amount(middle - shift, .10));
    double coverage =
        std::clamp((bright - dark - std::log2(.90 / .10)) / std::log2(.10 / .02), 0., 1.);
    return {shift,
            std::clamp(strength, 0., 2. / 3.) * (coverage * coverage * (3. - 2. * coverage))};
}

Correction priority(const LightMeter::Histogram &samples, bool pilot, MeterProfile profile) {
    constexpr unsigned mass = 2048 * 1024;
    uint32_t all[64];
    unsigned body = 0;
    for (unsigned i = 0; i < 64; ++i) {
        all[i] = samples[i] + samples[i + 64];
        body += samples[i + 64];
    }
    if (pilot && profile.key > 0) {
        // Airframe and exterior are metered separately. A camera trained
        // on the horizon should only adapt to the panel as it fills the view.
        const double t = std::clamp((double(body) / mass - .46) / .20, 0., 1.);
        const auto *bins = samples.data();
        if (t <= 0.) {
            return correction(bins, mass - body, profile);
        }
        if (t >= 1.) {
            return correction(bins + 64, body, profile);
        }
        return {std::lerp(correction(bins, mass - body, profile).shift,
                          correction(bins + 64, body, profile).shift, t * t * (3. - 2. * t)),
                0.};
    }
    if (!pilot || body == mass / 2) {
        return correction(all, mass, profile);
    }
    // At equal coverage use the whole view. From a 3:1 majority onward,
    // meter that subject alone. Interpolate the solved targets in stops
    // so the minority's darkest 0.5% cannot abruptly switch the camera.
    unsigned dominant = std::max(body, mass - body);
    Correction subject = correction(samples.data() + (body > mass / 2 ? 64 : 0), dominant, profile);
    if (dominant >= mass * 3 / 4) {
        return subject;
    }
    auto full = correction(all, mass, profile);
    double t = 4. * dominant / mass - 2.;
    double w = t * t * (3. - 2. * t);
    return {std::lerp(full.shift, subject.shift, w),
            std::lerp(full.compression, subject.compression, w)};
}

// Pool the field before the temporal filters. Luminance stays relative
// to the same diffuse reference as the physical camera. Each input
// saturates smoothly at bright emittances so the solar disc cannot
// control adaptation. A square root preserves the influence of shade.
double fieldShift(const LightMeter::Histogram &h, const Lens &lens, double surround) {
    static const auto weight = [] {
        std::array<double, 64> w{};
        for (size_t i = 0; i < w.size(); ++i) {
            const double r = std::exp2(.25 * double(i) - 11.);
            w[i] = std::sqrt(5 * r / (4 + r));
        }
        return w;
    }();
    double total = 0.;
    unsigned mass = 0;
    for (size_t i = 0; i < 64; ++i) {
        const unsigned n = h[i] + h[64 + i];
        total += weight[i] * n;
        mass += n;
    }
    total = mass ? total / mass : 1.;
    // The viewport samples only part of the forward hemisphere. Estimate
    // its solid angle from the four corner rays and use incident daylight
    // for the unseen surround. A zoomed-in sliver supplies correspondingly
    // little evidence for a change of illumination over the whole field.
    const double x = lens.right.w, y = lens.up.w;
    if (x > 0. && y > 0.) {
        const double fraction = 2. / pi * std::atan(x * y / std::sqrt(1. + x * x + y * y));
        const double peripheral = std::sqrt(5 * surround / (4 + surround));
        total = std::lerp(peripheral, total, std::sqrt(fraction));
    }
    // Partial constancy in daylight. A single dark surface is weak
    // evidence of a change in illumination, even across the whole field.
    const double s = 1.75 * std::log2(std::max(.0001, total));
    return s / std::sqrt(1. + s * s / (2.5 * 2.5));
}

double settle(double error, double dt, bool pilot) {
    // Integrate a constant EV/s slew, then exponential settling with
    // matching slope. The head-mounted profile follows the measured
    // panel and sky transitions in research/optics.
    double distance = std::abs(error);
    double rate = error > 0 ? (pilot ? 10. : 4.) : (pilot ? 2.5 : 2.);
    double width = pilot && error < 0 ? 1. / 3. : 1.;
    double budget = dt * rate;
    double straight = std::min(budget, std::max(0., distance - width));
    double left = (distance - straight) * std::exp((straight - budget) / width);
    return std::copysign(distance - left, error);
}
} // namespace

// Stanley-Davies light-adapted binocular diameter. The virtual lens is
// independent of the display. Zoom changes the apparent leaf size but
// neither the angular size of the monitor nor the observer's aperture.
double Autofocus::pupilMM(double luminance) {
    constexpr double field = pi * 22.5 * 22.5;
    return 2. + 11.5 / (std::pow(std::max(0., luminance) * (field / 846.), .41) + 2.);
}

double Autofocus::eyeScale(double gain, uint32_t height, double tanHalfFovY) {
    // Reconstruct the luminance of the adapted field from the same
    // middle grey used by the direct-view meter (recorded or live).
    double level = solar * (.18 / .82) / std::max(1.e-9, gain);
    // Wide framing minifies the retinal blur disc along with its subject.
    // Magnifying the image cannot enlarge the pupil seen by the player.
    return (height * .5 / std::max(displaySlope, tanHalfFovY)) * (.0005 * pupilMM(level));
}

Exposure LightMeter::advance(const SkyFrame &source, Sensor sensor, const Histogram *samples,
                             double dt, bool pilot, MeterProfile profile) {
    double gain = source.ambient.w;
    if (sensor.automatic) {
        double target;
        double surround = 1.;
        if (profile.key > 0) {
            double incidentGain = std::max(1.e-6, gain);
            reference = incidentGain / profile.key;
            target = std::log2(solar * scale / (saturation * incidentGain));
        } else {
            double sky = pi * dot(luma, source.ambient.xyz());
            double beam = std::max(0.f, source.sun.z) * dot(luma, source.direct.xyz());
            double lux = std::max(.01, (sky + beam) * solar);
            if (profile.vision && sky + beam > 0.) {
                // A partly sheltered observer. The unseen field receives
                // diffuse sky and, on average, half of the direct beam.
                surround = (sky + .5 * beam) / (sky + beam);
            }
            reference = solar * incident / (reflected * lux);
            target = std::log2(100. * lux / incident);
        }
        Correction tone{};
        if (profile.vision) {
            // Photopic temporal integration. Use the midpoint of the
            // 10–15 ms cone range for rapidly swept geometry and its
            // shadows. A change in the field level must not freeze a prop.
            if (sensor.shutter <= 0.) {
                sensor.shutter = .0125;
            }
            if (profile.key > 0.) {
                target += std::log2(profile.key / (.18 / .82));
            }
            if (samples) {
                target += fieldShift(*samples, source.lens, surround);
            }
        } else if (samples) {
            tone = priority(*samples, pilot, profile);
            target += tone.shift;
        }
        // The small sensor rides highlights with a shorter luminance range.
        // Let it briefly lag the pilot's gaze instead of boosting the entire cabin.
        if (sensor.glasses && profile.key <= 0) {
            target += .08 + .18 * tone.compression;
            tone.compression *= .76;
        }
        // Keep the controller inside attainable ISO and time limits. When
        // leaving darkness it can immediately start shortening the shutter.
        double limit = sensor.shutter > 0 ? std::clamp(sensor.shutter, shortest, longest) : longest;
        target = std::max(target, std::log2(aperture2 / (limit * 512.)) + sensor.compensation);
        if (sensor.shutter <= 0) {
            target = std::min(target, std::log2(aperture2 / shortest) + sensor.compensation);
        }
        if (dt < 0) {
            fast = slow = ev = target;
            compression = tone.compression;
        } else if (profile.vision) {
            // Rapid contrast recovery and slower adjustment of the field
            // level. Exact step solutions in stops, independent of cadence.
            const double tau = target > fast ? .080 : .045;
            fast += (target - fast) * (1. - std::exp(-dt / tau));
            slow += (target - slow) * (1. - std::exp(-dt / .50));
            ev = .8 * fast + .2 * slow;
            compression = 0.;
        } else {
            ev += settle(target - ev, dt * (sensor.glasses ? .72 : 1.), pilot);
            compression +=
                (tone.compression - compression) * (1. - std::exp(-dt * (pilot ? 7.5 : 4.)));
        }
        sensor.compression = float(compression);
        gain = solar * scale / saturation * std::exp2(-ev);
    }
    gain *= std::exp2(sensor.compensation);
    double wanted = gain / atBaseISO;
    double shutter = std::clamp(sensor.shutter > 0 ? sensor.shutter : wanted, shortest, longest);
    double iso = std::clamp(100. * (wanted / shutter), 100., 51200.);
    double transmission = sensor.shutter > 0 ? std::clamp(wanted / shutter, 0., 1.) : 1.;
    if (sensor.automatic) {
        gain = atBaseISO * shutter * (iso / 100.) * transmission;
    }
    return {gain, shutter, iso, transmission, sensor.compression};
}

void Optics::expose(uint32_t frame, SkyFrame &source, Sensor sensor, double time, bool pilot,
                    MeterProfile profile) {
    double dt = time - seconds;
    // Losing image correspondence invalidates temporal antialiasing. A
    // continuous observer keeps adapting and accommodating through a rapid
    // glance. Scene changes and seeks still explicitly reset().
    const bool track = sensor.automatic || (profile.vision && sensor.lockedEye);
    const bool reset = !track || !metering || observing != profile.vision ||
                       live != sensor.automatic || (sampling.cut() && !profile.vision) || dt < 0 ||
                       dt > .15;
    observing = profile.vision;
    if (reset) {
        for (auto &valid : ready) {
            valid = false;
        }
    }
    seconds = time;
    metering = track;
    live = sensor.automatic;
    // Renderer::record reuses a frame slot only after its fence has signalled.
    MeterPacket packet{};
    const bool hasReading = ready[frame];
    if (hasReading) {
        auto src = static_cast<const char *>(readings.ptr) + frame * sizeof(packet);
        std::memcpy(&packet, src, sizeof(packet));
    }
    bool primeNow = priming && hasReading;
    if (primeNow || !sensor.automatic) {
        priming = false;
    }
    // The histogram predates this frame by the number of frames in
    // flight. Apply the angular footprint at measurement time even
    // during a rapid change of magnification.
    auto reading = source;
    if (observing) {
        if (live && hasReading) {
            reading.lens.right.w = measuredField[frame].right;
            reading.lens.up.w = measuredField[frame].up;
        }
        measuredField[frame] = {source.lens.right.w, source.lens.up.w};
    }
    exposure = meter.advance(reading, sensor, hasReading ? &packet.histogram : nullptr,
                             reset || primeNow ? -1 : dt, pilot, profile);
    ready[frame] = false;

    const uint32_t viewportHeight = history[0].extent.height;
    // Recorded gains arrive through ambient.w. Match its precision on
    // live frames before computing the pupil and accommodation deadband.
    const double coc =
        profile.vision
            ? Autofocus::eyeScale(float(exposure.gain), viewportHeight, source.lens.up.w)
            : Autofocus::cocScale(double(source.lens.up.w), viewportHeight);
    if (track && !live) {
        meter.reference = exposure.gain / (.18 / .82);
    }
    cocScalePx = float(coc);
    maxCocPx = Autofocus::maxCoc(viewportHeight);
    autofocus = track && (!profile.fixedFocus || observing) && !sensor.glasses;
    if (autofocus) {
        const bool afValid = hasReading && packet.afWeight > 1e-4f;
        af.advance(double(packet.afDiopter), afValid, reset ? -1. : dt, coc, primeNow);
    } else {
        af.reset();
        if (sensor.glasses && !profile.fixedFocus) {
            af.focusDiopter = Sensor::wearableFocus;
        }
    }

    // Row readout left after stabilization and integration are measured in
    // displacements since the last sample, independent of the frame rate.
    double rate = !sampling.cut() && dt > .00001 && dt <= .15 ? 1. / dt : 0.;
    sampling.data.sensor.y = float(rate * exposure.shutter);
    sampling.data.sensor.z = float(rate * Sensor::scanSeconds);
    sampling.data.sensor.w = sensor.glasses ? -1.f - float(std::fmod(std::abs(time), 4096.)) : 0.f;
    source.lens.offset.z = float(exposure.shutter);
    source.lens.offset.w = sampling.data.sensor.x = profile.vision ? -1.f : exposure.compression;
    source.ambient.w = sampling.data.filter.w = float(exposure.gain);
}

bool Optics::measure(VkCommandBuffer cmd, uint32_t frame) {
    if (!metering) {
        return false;
    }
    const float pitch = observing ? 2.f * measuredField[frame].up / history[0].extent.height : 0.f;
    MeterRequest request{float(meter.reference), autofocus, pitch};
    histogram.bind(cmd, frame, &request);
    vkCmdDispatch(cmd, 1, 1, 1);
    constexpr auto bytes = sizeof(MeterPacket);
    bufferDependency(cmd, readings, frame * bytes, bytes, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                     VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_HOST_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                     VK_ACCESS_2_HOST_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    ready[frame] = true;
    return true;
}

void Optics::create(const Gpu &gpu, const Image &hdr, const Image &final) {
    static_assert(sizeof(ResolveFrame) == 128);
    constexpr VkDeviceSize stride = sizeof(MeterPacket);
    readings.create(gpu, stride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    histogram.compute(gpu, "optics_meter.comp",
                      {texture(hdr, gpu.linear), storage(readings, stride)}, sizeof(MeterRequest));

    const auto &limits = gpu.properties.limits;
    auto alignUp = [](VkDeviceSize bytes, VkDeviceSize align) {
        return align > 1 ? (bytes + align - 1) / align * align : bytes;
    };
    dofTileStride = alignUp(dofTileBytes, limits.minStorageBufferOffsetAlignment);
    dofParamStride = alignUp(sizeof(DofUniform), limits.minUniformBufferOffsetAlignment);
    dofTiles.create(gpu, dofTileStride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
    dofParams.create(gpu, dofParamStride * framesInFlight, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    dofHalf.create(gpu, dofHalfTotalBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
    std::memset(dofParams.ptr, 0, dofParams.size);

    for (auto &h : history) {
        h.create(gpu, hdr.extent, VK_FORMAT_R16G16B16A16_SFLOAT,
                 VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    }

    dofDilate.compute(gpu, "optics_dof_dilate.comp",
                      {slot(4, storage(dofTiles, dofTileStride)),
                       slot(5, uniform(dofParams, dofParamStride))});
    dofGather.compute(gpu, "optics_dof_gather.comp",
                      {slot(4, storage(dofTiles, dofTileStride)),
                       slot(5, uniform(dofParams, dofParamStride)), slot(6, storage(dofHalf))});

    for (unsigned i = 0; i < 2; ++i) {
        sensorHistory[i].compute(
            gpu, "sensor_history.comp",
            {texture(hdr, gpu.linear), texture(history[i ^ 1], gpu.linear), output(history[i])},
            sizeof(ResolveFrame));
        resolved[i].compute(gpu, "resolved.comp",
                            {texture(hdr, gpu.linear), texture(history[i ^ 1], gpu.linear),
                             output(history[i]), slot(4, storage(dofTiles, dofTileStride)),
                             slot(5, uniform(dofParams, dofParamStride)),
                             slot(6, storage(dofHalf))},
                            sizeof(ResolveFrame));
        pass[i].compute(gpu, gpu.nativeBgra ? "optics_dof.native.comp" : "optics_dof.comp",
                        {texture(hdr, gpu.linear), texture(history[i ^ 1], gpu.linear),
                         output(history[i]), output(final),
                         slot(4, storage(dofTiles, dofTileStride)),
                         slot(5, uniform(dofParams, dofParamStride)), slot(6, storage(dofHalf))});
    }
}

void Optics::draw(VkCommandBuffer cmd, uint32_t frame, bool historyOnly) {
    auto size = history[write].extent;
    VkImageMemoryBarrier2 preResolveImages[2]{imageBarrier(history[write ^ 1], sampled),
                                              imageBarrier(history[write], storeOnly)};
    VkDependencyInfo preResolveDep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    preResolveDep.imageMemoryBarrierCount = 2;
    preResolveDep.pImageMemoryBarriers = preResolveImages;
    if (historyOnly) {
        // Fixed-focus footage has its own lens response. It shares the
        // linear history but touches none of the split-focus scratch.
        vkCmdPipelineBarrier2(cmd, &preResolveDep);
        sensorHistory[write].bind(cmd, frame, &sampling.data);
        vkCmdDispatch(cmd, (size.width + 15) / 16, (size.height + 15) / 16, 1);
        write ^= 1;
        return;
    }
    const uint32_t tilesX = std::min((size.width + 15) / 16, dofMaxTileSide);
    const uint32_t tilesY = std::min((size.height + 15) / 16, dofMaxTileSide);
    uint32_t halfScale = 2;
    uint32_t halfW = (size.width + 1) / 2, halfH = (size.height + 1) / 2;
    if (uint64_t(halfW) * halfH > dofHalfCapacity) {
        halfScale = 4;
        halfW = (size.width + 3) / 4;
        halfH = (size.height + 3) / 4;
    }
    const bool dofActive = cocScalePx > 0.f && uint64_t(halfW) * halfH <= dofHalfCapacity;
    // Scale the DoF deadzone linearly with viewport height so 1080p, 1440p, and 4K share
    // identical angular sharpness and tile-bypass efficiency. On ultra-wide cockpit views
    // focused near infinity (where the entrance-pupil floor boosts headrest bokeh above
    // physical f/2.8), widen the permissible CoC smoothly so the 0.72 m 6-pack stays clearly
    // legible with gentle softness while the close arch (0.42 m) and headrest (0.20-0.28 m)
    // retain full bokeh; smoothly relax as AF racks onto close cockpit subjects.
    const float scaleY = std::max(0.5f, float(size.height) / 1080.f);
    const float coc1080 = cocScalePx / scaleY;
    const float wideT = std::clamp((3.4f - coc1080) / (3.4f - 2.04f), 0.f, 1.f);
    const float smoothWide = wideT * wideT * (3.f - 2.f * wideT);
    const float infT = 1.f - std::clamp(float(af.focusDiopter) / 1.0f, 0.f, 1.f);
    const float smoothInf = infT * infT * (3.f - 2.f * infT);
    const float wideDeadzone = std::lerp(0.95f, 2.35f, smoothInf);
    const float deadzonePx = observing ? dofDeadzonePx
                                      : std::lerp(dofDeadzonePx, wideDeadzone, smoothWide) * scaleY;
    const double pitch = 2. * measuredField[frame].up / size.height;
    const double displayPitch = 2. * displaySlope / size.height;
    DofUniform params{
        {float(af.focusDiopter), dofActive ? cocScalePx : 0.f, maxCocPx,
         sampling.data.filter.z >= 1.f ? 1.f : 0.f},
        {sampling.data.filter.w, sampling.data.sensor.x, deadzonePx, float(dofTileCapacity)},
        size.width,
        size.height,
        tilesX,
        tilesY,
        halfW,
        halfH,
        halfScale,
        dofHalfCapacity,
        {float(pitch), float(displayPitch / rad(1.)),
         float(.0025 / std::max(displayPitch, pitch)), 0.f}};
    std::memcpy(static_cast<char *>(dofParams.ptr) + frame * dofParamStride, &params,
                sizeof(params));

    // Batch pre-resolve image transitions and half-res scratch reuse into a single barrier.
    VkBufferMemoryBarrier2 preResolveBuf{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
    preResolveBuf.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    preResolveBuf.srcAccessMask =
        VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    preResolveBuf.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    preResolveBuf.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    preResolveBuf.srcQueueFamilyIndex = preResolveBuf.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    preResolveBuf.buffer = dofHalf.handle;
    preResolveBuf.offset = 0;
    preResolveBuf.size = dofHalfTotalBytes;

    VkBufferMemoryBarrier2 reuse[2]{preResolveBuf, preResolveBuf};
    reuse[1].buffer = dofTiles.handle;
    reuse[1].offset = frame * dofTileStride;
    reuse[1].size = dofTileStride;
    preResolveDep.bufferMemoryBarrierCount = 2;
    preResolveDep.pBufferMemoryBarriers = reuse;
    vkCmdPipelineBarrier2(cmd, &preResolveDep);

    resolved[write].bind(cmd, frame, &sampling.data);
    vkCmdDispatch(cmd, (size.width + 15) / 16, (size.height + 15) / 16, 1);

    {
        const VkDeviceSize sliceBase = frame * dofTileStride;
        if (dofActive) {
            bufferDependency(cmd, dofTiles, sliceBase, dofTileBytes,
                             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                             VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                             VK_ACCESS_2_SHADER_STORAGE_READ_BIT |
                                 VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
            dofDilate.bind(cmd, frame);
            vkCmdDispatch(cmd, (tilesX + 7) / 8, (tilesY + 7) / 8, 1);

            // Order both dilated tile reads and halfSrc reads before half-res bokeh gather.
            VkBufferMemoryBarrier2 barriers[2]{};
            barriers[0].sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
            barriers[0].srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            barriers[0].srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
            barriers[0].dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            barriers[0].dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
            barriers[0].srcQueueFamilyIndex = barriers[0].dstQueueFamilyIndex =
                VK_QUEUE_FAMILY_IGNORED;
            barriers[0].buffer = dofTiles.handle;
            barriers[0].offset = sliceBase;
            barriers[0].size = dofTileBytes;

            barriers[1] = barriers[0];
            barriers[1].dstAccessMask =
                VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
            barriers[1].buffer = dofHalf.handle;
            barriers[1].offset = 0;
            barriers[1].size = dofHalfTotalBytes;

            VkDependencyInfo gatherDep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            gatherDep.bufferMemoryBarrierCount = 2;
            gatherDep.pBufferMemoryBarriers = barriers;
            vkCmdPipelineBarrier2(cmd, &gatherDep);

            dofGather.bind(cmd, frame);
            vkCmdDispatch(cmd, (halfW + 7) / 8, (halfH + 7) / 8, 1);
        }

        // Order storage-image read of history[write] and storage-buffer reads of dofHalf /
        // dofTiles in one combined compute barrier before Pass 3 composite & display.
        VkImageMemoryBarrier2 readResolved{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        readResolved.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        readResolved.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        readResolved.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        readResolved.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
        readResolved.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        readResolved.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        readResolved.srcQueueFamilyIndex = readResolved.dstQueueFamilyIndex =
            VK_QUEUE_FAMILY_IGNORED;
        readResolved.image = history[write].handle;
        readResolved.subresourceRange = history[write].range;

        VkBufferMemoryBarrier2 readBuffers[2]{};
        readBuffers[0].sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
        readBuffers[0].srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        readBuffers[0].srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        readBuffers[0].dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        readBuffers[0].dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
        readBuffers[0].srcQueueFamilyIndex = readBuffers[0].dstQueueFamilyIndex =
            VK_QUEUE_FAMILY_IGNORED;
        readBuffers[0].buffer = dofHalf.handle;
        readBuffers[0].offset = 0;
        readBuffers[0].size = dofHalfTotalBytes;

        readBuffers[1] = readBuffers[0];
        readBuffers[1].buffer = dofTiles.handle;
        readBuffers[1].offset = sliceBase;
        readBuffers[1].size = dofTileBytes;

        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.imageMemoryBarrierCount = 1;
        dep.pImageMemoryBarriers = &readResolved;
        dep.bufferMemoryBarrierCount = dofActive ? 1u : 2u;
        dep.pBufferMemoryBarriers = readBuffers;
        vkCmdPipelineBarrier2(cmd, &dep);
        history[write].use = {VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                              VK_ACCESS_2_SHADER_STORAGE_READ_BIT};

        pass[write].bind(cmd, frame);
        vkCmdDispatch(cmd, (size.width + 7) / 8, (size.height + 7) / 8, 1);
    }
    write ^= 1;
}
} // namespace fly
