#include "optics.hpp"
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
} // namespace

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

double correction(const LightMeter::Histogram &samples) {
    // The geometric mean over the central 80% estimates the reflected
    // meter shift from incident light. The broad highlight estimate
    // ignores the top 0.5%, including the solar disc and sparse glints.
    constexpr double mass = 2048 * 1024;
    double area = 0, middle = 0, bright = 0;
    for (int i = 0; i < 64; ++i) {
        double start = area;
        area += samples[i];
        auto within = [&](double lo, double hi) {
            return std::max(0., std::min(area, hi * mass) - std::max(start, lo * mass));
        };
        double value = .25 * (i - 36);
        middle += within(.1, .9) * value;
        bright += within(.96, .995) * value;
    }
    middle /= mass * .8;
    bright /= mass * .035;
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
    return std::clamp(std::max(shift, ceiling), -3., 2.);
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

Exposure LightMeter::advance(const SkyFrame &source, Sensor sensor, const Histogram *samples,
                             double dt, bool pilot) {
    double gain = source.ambient.w;
    if (sensor.automatic) {
        double sky = pi * dot(luma, source.ambient.xyz());
        double beam = std::max(0.f, source.sun.z) * dot(luma, source.direct.xyz());
        double lux = std::max(.01, (sky + beam) * solar);
        reference = solar * incident / (reflected * lux);
        double target = std::log2(100. * lux / incident);
        if (samples) {
            target += correction(*samples);
        }
        // Keep the controller inside attainable ISO and time limits. When
        // leaving darkness it can immediately start shortening the shutter.
        double limit = sensor.shutter > 0 ? std::clamp(sensor.shutter, shortest, longest) : longest;
        target = std::max(target, std::log2(aperture2 / (limit * 512.)) + sensor.compensation);
        if (sensor.shutter <= 0) {
            target = std::min(target, std::log2(aperture2 / shortest) + sensor.compensation);
        }
        if (dt < 0) {
            ev = target;
        } else {
            ev += settle(target - ev, dt, pilot);
        }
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

void Optics::expose(uint32_t frame, SkyFrame &source, Sensor sensor, double time, bool pilot) {
    double dt = time - seconds;
    bool reset = !sensor.automatic || !metering || sampling.cut() || dt < 0 || dt > .15;
    if (reset) {
        for (auto &valid : ready) {
            valid = false;
        }
    }
    seconds = time;
    metering = sensor.automatic;
    // Renderer::record reuses a frame slot only after its fence has signalled.
    LightMeter::Histogram data;
    if (ready[frame]) {
        auto src = static_cast<const char *>(readings.ptr) + frame * sizeof(data);
        std::memcpy(data.data(), src, sizeof(data));
    }
    exposure =
        meter.advance(source, sensor, ready[frame] ? &data : nullptr, reset ? -1 : dt, pilot);
    ready[frame] = false;
    source.lens.offset.z = float(exposure.shutter);
    source.ambient.w = sampling.data.filter.w = float(exposure.gain);
}

bool Optics::measure(VkCommandBuffer cmd, uint32_t frame) {
    if (!metering) {
        return false;
    }
    float reference = float(meter.reference);
    histogram.bind(cmd, frame, &reference);
    vkCmdDispatch(cmd, 1, 1, 1);
    VkMemoryBarrier2 toHost{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    toHost.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    toHost.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    toHost.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    toHost.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo transfer{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    transfer.memoryBarrierCount = 1;
    transfer.pMemoryBarriers = &toHost;
    vkCmdPipelineBarrier2(cmd, &transfer);
    ready[frame] = true;
    return true;
}

void Optics::create(const Gpu &gpu, const Image &hdr, const Image &final) {
    static_assert(sizeof(ResolveFrame) == 112);
    constexpr VkDeviceSize stride = sizeof(LightMeter::Histogram);
    readings.create(gpu, stride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    histogram.compute(gpu, "optics_meter.comp",
                      {texture(hdr, gpu.linear), storage(readings, stride)}, sizeof(float));
    for (auto &h : history) {
        h.create(gpu, hdr.extent, VK_FORMAT_R16G16B16A16_SFLOAT,
                 VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    }
    for (unsigned i = 0; i < 2; ++i) {
        pass[i].compute(gpu, gpu.nativeBgra ? "optics.native.comp" : "optics.comp",
                        {texture(hdr, gpu.linear), texture(history[i ^ 1], gpu.linear),
                         output(history[i]), output(final)},
                        sizeof(ResolveFrame));
    }
}

void Optics::draw(VkCommandBuffer cmd, uint32_t frame) {
    auto size = history[write].extent;
    history[write ^ 1].transition(cmd, sampled);
    history[write].transition(cmd, storeOnly);
    pass[write].bind(cmd, frame, &sampling.data);
    vkCmdDispatch(cmd, (size.width + 7) / 8, (size.height + 7) / 8, 1);
    write ^= 1;
}
} // namespace fly
