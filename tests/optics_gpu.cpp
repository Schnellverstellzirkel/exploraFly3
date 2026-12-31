#include "optics.hpp"
#include <array>
#include <cstdio>
#include <cstring>
#include <exception>

using namespace fly;

int main() try {
    Gpu gpu;
    gpu.open();
    // Odd dimensions exercise workgroup and texture boundaries.
    constexpr int w = 143, h = 79;
    constexpr VkExtent2D size{w, h};
    Image hdr, final;
    hdr.create(gpu, size, VK_FORMAT_R16G16B16A16_SFLOAT,
               VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    final.create(gpu, size, VK_FORMAT_R8G8B8A8_UNORM,
                 VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    Buffer input, copy;
    input.create(gpu, w * h * 8, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    copy.create(gpu, w * h * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Optics optics;
    optics.create(gpu, hdr, final);
    auto resolve = [&]() {
        auto cmd = gpu.begin();
        hdr.transition(cmd, copyTo);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {w, h, 1};
        vkCmdCopyBufferToImage(cmd, input.handle, hdr.handle, copyTo.layout, 1, &region);
        hdr.transition(cmd, sampled);
        final.transition(cmd, storeOnly);
        // Repeated frame slot zero is intentional. History follows submission order.
        optics.draw(cmd, 0);
        final.readback(cmd, copy);
        gpu.finish(cmd);
        return static_cast<const unsigned char *>(copy.ptr);
    };

    auto render = [&](int frame, double offset, bool moving, bool reset) {
        if (reset) {
            optics.sampling.reset();
        }
        Camera camera;
        double focal = .5 * h / std::tan(camera.verticalFov * .5);
        AirView craft{moving, false, {offset * 20 / focal, 20., 0.}};
        auto pose = optics.sampling.advance(size, camera, craft, {}, frame / 180.);
        auto dst = static_cast<_Float16 *>(input.ptr);
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                double u = x + .5 + .5 * w * pose.offsetX - w * .5;
                double v = y + .5 + .5 * h * pose.offsetY - h * .5;
                bool surface = moving ? std::abs(u - offset) < 8 && std::abs(v) < 18 : u > .253 * v;
                float depth = surface ? (moving ? -20 : 20) : 130;
                float light = surface ? .11f : .0025f;
                for (int j = 0; j < 3; j++) {
                    *dst++ = _Float16(light);
                }
                *dst++ = _Float16(depth);
            }
        }
        return resolve();
    };
    auto first = render(0, 0, false, true);
    std::array<unsigned char, w * h * 4> cold;
    std::memcpy(cold.data(), first, cold.size());
    const int low = first[0], high = first[(w - 1) * 4];
    if (high - low < 90) {
        return 1;
    }
    int partial = 0;
    for (int frame = 1; frame <= 24; frame++) {
        auto data = render(frame, 0, false, false);
        for (int i = 0; i < w * h; i++, data += 4) {
            if (data[3] != 255 || data[0] < low - 2 || data[0] > high + 2) {
                return 2;
            }
            if (frame > 16 && data[0] > low + 5 && data[0] < high - 5) {
                partial++;
            }
        }
    }
    int trail = 0;
    for (int frame = 0; frame < 24; frame++) {
        double offset = (frame - 12) * 4.25;
        auto data = render(frame, offset, true, false);
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++, data += 4) {
                if (std::abs(x + .5 - w * .5 - offset) > 10 || std::abs(y + .5 - h * .5) > 20) {
                    trail = std::max(trail, std::abs(int(data[0]) - low));
                }
            }
        }
    }
    if (std::memcmp(render(0, 0, false, true), cold.data(), cold.size())) {
        return 3;
    }
    // A centred analytic sample must not spread into adjacent pixels.
    // Move one prefiltered vertical rigging strand a pixel per frame.
    auto signal = static_cast<_Float16 *>(input.ptr);
    auto strand = [&](int frame) {
        optics.sampling.advance(size, {}, {}, {}, frame / 120.);
        for (int i = 0; i < w * h; ++i) {
            bool hit = !frame || i % w == w / 2 - 8 + frame;
            _Float16 light = _Float16(hit ? .045f : .0025f);
            signal[4 * i] = signal[4 * i + 1] = signal[4 * i + 2] = light;
            signal[4 * i + 3] = _Float16(hit ? 0 : 130);
        }
        return resolve();
    };
    optics.reset();
    std::memcpy(cold.data(), strand(0), cold.size());
    int spill = 0;
    for (int frame = 1; frame <= 16; ++frame) {
        auto output = strand(frame);
        for (int i = 0; i < w * h; ++i) {
            int measured = output[4 * i];
            if (i % w == w / 2 - 8 + frame) {
                if (measured != cold[4 * i]) {
                    return 11;
                }
            } else {
                spill = std::max(spill, std::abs(measured - low));
            }
        }
    }
    printf("Analytic strand, centre unchanged and peak spill %d/255\n", spill);
    if (spill > 1) {
        return 12;
    }
    // Single-frame transfer over primaries, signed out-of-gamut inputs and
    // scene-linear exposure brackets. Compare the GPU's analytical slope
    // with an independent pair of double-precision endpoint evaluations.
    optics.reset();
    optics.sampling.advance(size, {}, {}, {.exposure = 1}, 0.);
    constexpr V3 colours[] = {{1, 1, 1},     {1, 0, 0},      {0, 1, 0},       {0, 0, 1},
                              {.8, .5, .3},  {.35, .8, .2},  {.21, .33, .79}, {-.07, .72, 1.},
                              {1, .1, -.28}, {-.2, -.1, -.6}};
    for (int i = 0; i < w * h; ++i) {
        V3 rgb = colours[i % std::size(colours)] * std::exp2(-14. + 28. * i / (w * h));
        signal[4 * i] = _Float16(rgb.x);
        signal[4 * i + 1] = _Float16(rgb.y);
        signal[4 * i + 2] = _Float16(rgb.z);
        signal[4 * i + 3] = _Float16(10);
    }
    for (float strength : {0.f, .5f, 2.f / 3.f, 1.f}) {
        optics.sampling.data.sensor.x = strength;
        auto shown = resolve();
        double error = 0;
        for (int i = 0; i < w * h; ++i) {
            V3 x{signal[4 * i], signal[4 * i + 1], signal[4 * i + 2]};
            double y0 = std::max(0., dot(x, {.2126, .7152, .0722})) / (.18 / .82);
            x = x * std::pow(1. + (18. / pi) / (y0 * y0 + 1. / (512. * 512.)), .5 * strength);
            double sensor[] = {dot(x, {.6787649647, .1722751552, .1489598801}),
                               dot(x, {.1381599687, .6914825815, .1703574498}),
                               dot(x, {.0617154255, .2329016026, .7053829719})};
            auto [lo, hi] = std::minmax_element(sensor, sensor + 3);
            auto evaluate = [](double z) {
                double q = std::max(0., z);
                double f = q * (q + .0335);
                return f / (f + .0335 + .18 / .82);
            };
            auto interp = [&](double value) {
                if (*hi - *lo < 1e-10) {
                    return evaluate(value);
                }
                double weight = (value - *lo) / (*hi - *lo);
                double secant = std::lerp(evaluate(*lo), evaluate(*hi), weight);
                if (*hi <= 0.) {
                    return 0.;
                }
                double ratio = evaluate(*hi) / *hi;
                double slope = (evaluate(*hi) - evaluate(*lo)) / (*hi - *lo);
                return slope > ratio ? std::lerp(secant, value * ratio, .8) : secant;
            };
            double out[] = {interp(x.x), interp(x.y), interp(x.z)};
            auto [min, max] = std::minmax_element(out, out + 3);
            double foot = std::min(0., *min);
            double peak = std::max(1., *max);
            for (int k = 0; k < 3; ++k) {
                double y = (out[k] - foot) / (peak - foot);
                double code =
                    255 * (y < .0031308 ? 12.92 * y : 1.055 * std::pow(y, 1. / 2.4) - .055);
                double diff = std::abs(shown[i * 4 + k] - code);
                error = std::max(error, diff);
            }
        }
        printf(
            "Camera response at %.5f, %d RGB samples over 28 stops, max dithered error %.4f/255\n",
            double(strength), w * h, error);
        if (error > 1.01) {
            return 10;
        }
    }
    // Uniform targets exactly three stops apart from the grey corresponding
    // to the horizontal irradiance. Read through both independent frame slots.
    SkyFrame source{};
    source.sun.z = 1;
    source.direct = pack({.3125, .3125, .3125});
    Sensor camera{.automatic = true};
    auto expose = [&](unsigned index, float value, bool still = false, bool mixed = false,
                      int cabin = 0, bool pilot = false, bool vision = false, int left = 0) {
        auto slot = index % framesInFlight;
        double time = still ? 0. : index / 60.;
        optics.sampling.advance(size, {}, {}, {}, time);
        optics.expose(slot, source, camera, time, pilot, {.vision = vision});
        if (source.lens.offset.z != float(optics.exposure.shutter) ||
            source.ambient.w != optics.sampling.data.filter.w ||
            source.lens.offset.w != optics.sampling.data.sensor.x ||
            source.lens.offset.w != (vision ? -1.f : optics.exposure.compression)) {
            return -1.;
        }
        auto cmd = gpu.begin();
        hdr.transition(cmd, copyTo);
        if (mixed || cabin > 0) {
            for (int i = 0; i < w * h; ++i) {
                bool inside = i % w >= left && i % w < left + cabin;
                float outside = mixed && i % w >= w / 2 ? .125f : value;
                _Float16 light = _Float16(inside ? .001953125f : outside);
                signal[4 * i] = signal[4 * i + 1] = signal[4 * i + 2] = light;
                signal[4 * i + 3] = _Float16(inside ? -1 : 40);
            }
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageExtent = {w, h, 1};
            vkCmdCopyBufferToImage(cmd, input.handle, hdr.handle, copyTo.layout, 1, &region);
        } else {
            VkClearColorValue light{{value, value, value, 40}};
            vkCmdClearColorImage(cmd, hdr.handle, copyTo.layout, &light, 1, &hdr.range);
        }
        hdr.transition(cmd, sampled);
        if (!optics.measure(cmd, slot)) {
            return -1.;
        }
        gpu.finish(cmd);
        return optics.exposure.gain;
    };
    optics.sampling.reset();
    double gain = expose(0, .015625f);
    if (gain <= 0 || expose(1, .015625f) != gain) {
        return 6;
    }
    for (unsigned i = 2; i < 10; ++i) {
        if (std::abs(expose(i, .015625f) - gain) > 1e-8) {
            return 7;
        }
    }
    double darkest = 0, brightest = 0;
    for (unsigned i = 10; i < 80; ++i) {
        darkest = expose(i, .001953125f);
    }
    for (unsigned i = 80; i < 170; ++i) {
        brightest = expose(i, .125f);
    }
    double lift = std::log2(darkest / gain), trim = std::log2(brightest / gain);
    double expected = 3. - std::exp(2. - 2. * (70 - framesInFlight) / 60);
    if (std::abs(lift - expected) > 1e-5 || trim > -.70 || trim < -.74 ||
        !std::isfinite(lift + trim)) {
        return 8;
    }
    optics.sampling.reset();
    if (std::abs(expose(170, .125f) - gain) > 1e-8) {
        return 9;
    }
    printf("Asynchronous metering, shadow +%.5f, bright %.5f EV, reset matches\n", lift, trim);
    // The recorder holds world time fixed while it fills temporal history.
    // Settle once on the first completed photograph, then hold the result
    // even if later samples differ. Locked replay must ignore the request.
    optics.reset();
    Exposure primed;
    for (unsigned i = 0; i < 12; ++i) {
        if (i == framesInFlight) {
            optics.prime();
        }
        double g = expose(i, 1.f / 16384, true, i == 0);
        if (i == framesInFlight) {
            primed = optics.exposure;
        }
        if (i < framesInFlight
                ? g != gain
                : g != primed.gain || optics.exposure.compression != primed.compression) {
            return 13;
        }
    }
    // The bright half is eight times grey, with the highlight ceiling
    // at 0.8 / (12.5 / 120) = 7.68 times grey.
    if (std::abs(primed.gain / gain - .96) > 1e-6 || primed.compression < .54f ||
        primed.compression > .55f) {
        return 14;
    }
    optics.prime();
    source.ambient.w = 12;
    optics.expose(0, source, {.shutter = .002, .compression = .25f}, 0.);
    if (optics.exposure.gain != 12 || optics.exposure.shutter != .002 ||
        optics.exposure.compression != .25f) {
        return 15;
    }
    for (unsigned i = 0; i < 2 * framesInFlight; ++i) {
        if (expose(i, 1.f / 16384, true, true) != gain || optics.exposure.compression != 0) {
            return 16;
        }
    }
    printf("Offline warm-up at fixed time, gain %.4f, compression %.5f, replay unchanged\n",
           primed.gain, double(primed.compression));
    auto priority = [&](int columns, bool pilot) {
        optics.reset();
        double g = 0;
        for (unsigned i = 0; i <= framesInFlight; ++i) {
            if (i == framesInFlight) {
                optics.prime();
            }
            g = expose(i, .015625f, true, false, columns, pilot);
        }
        return std::log2(g / gain);
    };
    double forward = priority(w / 5, true), down = priority(w * 4 / 5, true);
    double combined = priority(w / 5, false);
    printf("Pilot priority at 20%% and 80%% cabin coverage, %.5f and %.5f EV, external %.5f EV\n",
           forward, down, combined);
    if (!std::isfinite(forward + down + combined) || std::abs(forward) > 1e-6 ||
        std::abs(down - 3.) > 1e-6 || combined < .1 || combined > 1.) {
        return 17;
    }
    // A trace locks gain and shutter while accommodation continues to
    // use the actual geometry under the centre of the field.
    optics.reset();
    for (unsigned i = 0; i <= framesInFlight; ++i) {
        if (i == framesInFlight) {
            optics.prime();
        }
        expose(i, .015625f, true, false, w, true, true);
    }
    auto liveEye = optics.exposure;
    float focus = optics.focusDiopter(), blur = optics.cocScale();
    optics.reset();
    camera = {.shutter = liveEye.shutter, .lockedEye = true};
    for (unsigned i = 0; i <= framesInFlight; ++i) {
        source.ambient.w = float(liveEye.gain);
        if (i == framesInFlight) {
            optics.prime();
        }
        expose(i, .015625f, true, false, w, true, true);
    }
    printf("Eye at 1 m, automatic and locked %.4f/%.4f D, %.4f/%.4f px/D\n", focus,
           optics.focusDiopter(), blur, optics.cocScale());
    if (std::abs(focus - 1.) > .01 || focus != optics.focusDiopter() ||
        std::abs(blur - optics.cocScale()) > 1.e-5 || optics.exposure.gain != float(liveEye.gain)) {
        return 18;
    }
    // At a wide field of view, the same number of pixels corresponds
    // to more solid angle in the middle. Changing the zoom after the
    // measurement must leave that reading attached to its own frustum.
    auto stripe = [&](int left, bool zoom) {
        optics.reset();
        camera = {.automatic = true};
        Camera view{};
        double result = 0.;
        for (unsigned i = 0; i <= framesInFlight; ++i) {
            if (i == framesInFlight) {
                optics.prime();
            }
            const double degrees = zoom && i == framesInFlight ? 1. : 124.;
            view.verticalFov = actionFov(double(w) / h, rad(degrees));
            source.lens = view.lens(double(w) / h);
            result = expose(i, .015625f, true, false, w / 4, true, true, left);
        }
        return result;
    };
    const double sideGain = stripe(0, false), middleGain = stripe(3 * w / 8, false);
    printf("Eye · shaded quarter on the side/centre %.4f/%.4f\n", sideGain, middleGain);
    if (middleGain < 1.10 * sideGain || middleGain != stripe(3 * w / 8, true)) {
        return 20;
    }
    // A diagonal illumination boundary crosses both complete and partial
    // tiles. Keep the two plateaus uniform. Neither side should acquire a
    // halo when a dark neighbouring surface enters the adaptation estimate.
    auto direct = [&](double fov, auto lightAt) {
        optics.reset();
        Camera view{};
        view.verticalFov = actionFov(double(w) / h, rad(fov));
        optics.sampling.advance(size, view, {}, {}, 0.);
        SkyFrame sunlit{view.lens(double(w) / h)};
        sunlit.ambient.w = 1.f;
        optics.expose(0, sunlit, {.lockedEye = true}, 0., true, {.vision = true});
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                int j = 4 * (y * w + x);
                auto [light, depth] = lightAt(x, y);
                signal[j] = signal[j + 1] = signal[j + 2] = _Float16(light);
                signal[j + 3] = _Float16(depth);
            }
        }
        return resolve();
    };
    auto angle = [](int x, int y) { return x * 2 + y > w + h / 2; };
    auto edge = direct(124., [&](int x, int y) {
        return angle(x, y) ? std::pair{.12f, 600.f} : std::pair{.002f, -.75f};
    });
    int lo[2]{255, 255}, hi[2]{};
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int k = angle(x, y), v = edge[4 * (y * w + x)];
            lo[k] = std::min(lo[k], v);
            hi[k] = std::max(hi[k], v);
        }
    }
    const int halo = std::max(hi[0] - lo[0], hi[1] - lo[1]);
    // Fine graduations on a 75 cm dial should remain clear while the
    // observer looks outside. Keep distinct extended highlights too.
    auto dial = direct(124., [&](int x, int) {
        if (x >= w / 2) {
            return std::pair{x < w * 3 / 4 ? 1.6f : 3.2f, 600.f};
        }
        return std::pair{x % 8 ? .004f : .07f, -.75f};
    });
    auto centre = [&](int x) { return int(dial[4 * ((h / 2) * w + x)]); };
    const int ink = centre(32), paint = centre(33);
    const int cloud = centre(w * 7 / 8) - centre(w * 5 / 8);
    printf("Eye · shaded dial %d–%d, bright stop %d codes, diagonal spread %d codes\n", paint,
           ink, cloud, halo);
    if (halo > 3 || lo[0] < 15 || paint < 20 || ink - paint < 50 || cloud < 10) {
        return 19;
    }
    printf("Temporal resolve, %d partial edge pixels over 8 phases and %d/255 worst trail outside "
           "a moving silhouette\n",
           partial, trail);
    return partial > h * 4 && trail <= 2 ? 0 : 4;
} catch (const std::exception &error) {

    fprintf(stderr, "%s\n", error.what());
    return 5;
}
