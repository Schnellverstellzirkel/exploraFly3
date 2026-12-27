#include "rotorview.hpp"
#include "frames.hpp"
#include "loft.hpp"
#include "camera.hpp"
#include "optics.hpp"
#include <array>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace fly;

namespace {
constexpr int size = 256;
constexpr int tiles = 16;
constexpr int supersamples = tiles * tiles;
constexpr unsigned stride = 1024;
constexpr VkExtent2D dims{size, size};
constexpr VkExtent2D sheet{size * tiles, size *tiles};
constexpr V3 centre{0, (wyvern::frontRotor + wyvern::rearRotor) / 2, 0};
constexpr VkFormat hdr = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr VkFormat atlas = VK_FORMAT_R8G8B8A8_UNORM;
constexpr VkFormat depth = VK_FORMAT_D32_SFLOAT;

struct Study {
    const char *name;
    V3 eye;
    double fov;
    double seconds;
    double phase;
    double rpm = 1200;
    double scan{};
};

constexpr Study studies[]{
    {"axis", {0, 12, 0}, 35, .000396, 13},
    {"aligned", {0, 12, 0}, 35, .000396, 21},
    {"rear", {0, -3, .5}, 33, .000125, 9},
    {"eye", wyvern::eye, 49, .000396, 43},
    {"fin", wyvern::finCamera, 26, .000396, 17},
    {"port", wyvern::portCamera, 40, .000396, 14},
    {"oblique", {9, 8, .35}, 30, .000396, 11},
    {"profile", {7, 5.25, .25}, 39, .000396, 18},
    {"between", {6, centre.y, 0}, 45, .000396, 32},
    {"slow", {0, 12, 0}, 35, .000396, 16, 75},
    {"open", {0, 12, 0}, 35, 1. / 120., 12},
    {"nd-eye", wyvern::eye, 49, 1. / 120., 43},
    {"open-wing", wyvern::portCamera, 40, 1. / 120., 14},
    {"whole", {0, 11.8, 1.3}, 36, 1. / 80., 21},
    {"multiple", {-4, 10, 1.3}, 40, 1. / 60., 25, 1230},
    {"wide-edge", {8, 5.25, .25}, 39, 1. / 120., 18},
    {"distant", {2, -52, .5}, 58, .000396, 16},
    {"near-rest", {0, 12, 0}, 35, .000125, 16, .1},
    {"cross", {-.1, -12, 2}, 42, 1. / 120., 173},
    {"far", {0, -100, 2}, 58, .000396, 58},
    {"tiny", {0, -180, 2}, 58, .000396, -152},
    {"tiny-side", {80, -27, 1}, 58, .000396, 18},
};

struct Uniform {
    Lens lens;
    F4 sun, direct, ambient, anchor, eye, options, sweep;
    Lens mirror;
    F4 waves[8];
    F4 wingCentre, lightX, lightY;
};

struct Push {
    F4 origin, x, y, z, controls, rotors, instruments, engine;
};

static_assert(sizeof(Push) == 128);

struct Pixel {
    _Float16 r, g, b, a;
};

struct Work {
    Gpu gpu;
    Buffer scene, mesh, copy, actual;
    VkDeviceSize first{};
    wyvern::Builder model;
    Image map, constant, sheetImage, sheetDepth, ideal, test, testDepth;
    Pass reference, reduce, mask, occlude, stationary;
    RotorView rotors;
    Push params;
    std::vector<F4> dense;

    void create(bool focus = false) {
        gpu.open();
        model.beginRotors = model.indices.size();
        model.rotors();
        model.endRotors = model.indices.size();
        // Opaque shaft common to both renders, no aircraft-specific mask.
        model.rod(wyvern::spinner, {0, 4.52, 0}, {0, 5.4, 0}, .415, .415, 80);
        model.rod(wyvern::spinner, {0, 4.52, 0}, {0, 4.519, 0}, .415, 0., 80);
        model.rod(wyvern::spinner, {0, 5.4, 0}, {0, 5.401, 0}, .415, 0., 80);
        model.hull = model.indices.size();
        first = sizeof(wyvern::Vertex) * model.vertices.size();
        mesh.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                    model.vertices.data(), first, model.indices.data(), 4 * model.indices.size());
        scene.create(gpu, stride * framesInFlight, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
        memset(scene.ptr, 0, scene.size);
        for (Buffer *b : {&copy, &actual}) {
            b->create(gpu, sizeof(Pixel) * size * size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        }
        constexpr auto z = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        bool compact = focus || std::getenv("ROTOR_TEST_D16") != nullptr;
        uint32_t side = focus ? 2048 : (compact ? 1536 : 1024);
        map.create(gpu, {side, side}, compact ? VK_FORMAT_D16_UNORM : depth,
                   z | VK_IMAGE_USAGE_SAMPLED_BIT);
        sheetImage.create(gpu, sheet, atlas,
                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        sheetDepth.create(gpu, sheet, depth, z);
        ideal.create(gpu, dims, hdr, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        test.create(gpu, dims, hdr,
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        testDepth.create(gpu, dims, depth, z);
        uint32_t data = 0x18181818;
        constant.upload(gpu, {1, 1}, atlas, &data, sizeof(data));
        auto u = uniform(scene, stride);
        auto m = storage(mesh);
        m.buffer.range = first;
        auto t = texture(constant, gpu.linear);
        rotors.create(gpu, model, u, constant, constant, map);
        auto f = texture(rotors.sections, gpu.linear);
        mask.graphics(gpu, "rotorview.vert", "rotorview-mask.frag",
                      {hdr, depth, VK_CULL_MODE_BACK_BIT, false, true},
                      {u, f, t, t, texture(map, gpu.nearest), t, slot(8, t)}, sizeof(Push));
        reference.graphics(gpu, "rotorview-reference.vert", "rotorview-reference.frag",
                           {atlas, depth, VK_CULL_MODE_NONE}, {u, m}, sizeof(Push));
        occlude.graphics(gpu, "rotorview-reference.vert", "rotorview-reference.frag",
                         {hdr, depth, VK_CULL_MODE_NONE}, {u, m}, sizeof(Push));
        stationary.graphics(gpu, "rotorview-reference.vert", nullptr,
                            {.depth = map.format, .cull = VK_CULL_MODE_NONE}, {u, m}, sizeof(Push));
        reduce.compute(gpu, "rotorview-resolve.comp",
                       {texture(sheetImage, gpu.nearest), output(ideal)}, sizeof(F4));
        auto cmd = gpu.begin();
        beginDrawing(cmd, nullptr, &map, true);
        vkCmdEndRendering(cmd);
        map.transition(cmd, sampled);
        gpu.finish(cmd);
    }

    void select(Study v, double aspect = 1, bool shadows = false) {
        V3 k = unit(centre - v.eye);
        Camera camera;
        camera.axes = orientation(std::atan2(k.x, k.y), std::asin(k.z));
        camera.verticalFov = rad(v.fov);
        Uniform u{};
        u.lens = camera.lens(aspect);
        u.lens.offset.z = float(v.seconds);
        V3 sun = shadows ? -k : unit(V3{.53, .85, .39});
        u.sun = pack(sun);
        u.direct = pack({.9, .9, .9});
        u.ambient = pack({.04, .04, .05});
        u.anchor = {.5, .5, 1, 1};
        u.eye.w = 1;
        u.wingCentre = pack(-v.eye, 1.);
        V3 r = unit(cross(zenith, sun), east);
        u.lightX = pack(r / 15.75, 1. / 15.75);
        u.lightY = pack(cross(sun, r) / -15.75, v.scan);
        for (unsigned i = 0; i < framesInFlight; i++) {
            std::memcpy(static_cast<char *>(scene.ptr) + i * stride, &u, sizeof(u));
        }
        params = {pack(-v.eye), pack(east), pack(north), pack(zenith)};
        params.rotors = {float(rad(v.phase)), float(wyvern::rearOffset - rad(v.phase)),
                         float(v.rpm), 0};
    }

    void intervals() {
        // Check the actual GPU antiderivative against explicit intersections
        // of a finite shutter with shifted copies of both time intervals.
        constexpr unsigned count = 16384;
        constexpr double period = pi / 2;

        struct Case {
            F4 b, t, moments;
        };

        Buffer data;
        data.create(gpu, sizeof(Case) * count, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
        auto cases = static_cast<Case *>(data.ptr);
        uint32_t state = 1337;
        auto u = [&]() {
            state = 1664525u * state + 1013904223u;
            return state / 4294967296.;
        };
        for (unsigned i = 0; i < count; i++) {
            float a = float((u() - .5) * period), b = float((u() - .5) * period);
            float primary = i % 17 == 0 ? 0.f : float(u() * period * 1.25);
            float second = i % 19 == 0 ? 0.f : float(u() * period * 1.25);
            float travel =
                i % 7 == 0 ? float(period * (1 + i % 4)) : float(.001 + u() * period * 5.);
            cases[i] = {{a, a + primary, b, b + second}, {0, 0, 0, travel}};
        }
        Pass evaluate;
        evaluate.compute(
            gpu, "rotorview-period.comp",
            {uniform(scene, stride), texture(rotors.sections, gpu.linear), storage(data)},
            sizeof(Push));
        auto cmd = gpu.begin();
        Push empty{};
        evaluate.bind(cmd, 0, &empty);
        vkCmdDispatch(cmd, count / 64, 1, 1);
        gpu.finish(cmd);
        double worst = 0., worstMoment = 0.;
        for (unsigned i = 0; i < count; i++) {
            auto [bands, values, moments] = cases[i];
            double half = values.w * .5;
            auto length = [](double lo, double hi) { return std::max(0., hi - lo); };
            double x = 0., y = 0., both = 0., firstMoment = 0.;
            for (int j = -4; j <= 4; j++) {
                double lo = std::max(-half, bands.x + j * period);
                double hi =
                    std::min(half, std::min(bands.x + period, double(bands.y)) + j * period);
                x += length(lo, hi);
                auto moment = [&](double a, double b) {
                    return length(a, b) * (.5 * (a + b) - (bands.x + j * period));
                };
                firstMoment += moment(lo, hi);
                for (int k = -4; k <= 4; k++) {
                    double start = std::max(-half, bands.z + k * period);
                    double end =
                        std::min(half, std::min(bands.z + period, double(bands.w)) + k * period);
                    if (j == 0) {
                        y += length(start, end);
                    }
                    both += length(std::max(lo, start), std::min(hi, end));
                    firstMoment -= moment(std::max(lo, start), std::min(hi, end));
                }
            }
            double error = fly::length(values.xyz() - V3{x, y, both} / values.w);
            if (!(error < .0005)) {
                throw std::runtime_error("Periodic shutter integral failed");
            }
            worst = std::max(worst, error);
            double width = double(bands.y) - bands.x;
            if (width < period && x - both > .0005) {
                double expected = firstMoment / (x - both);
                double delta = std::abs(expected + bands.x - moments.y);
                if (!(delta < .002)) {
                    throw std::runtime_error("Conditional exposure moment failed");
                }
                worstMoment = std::max(worstMoment, delta);
            }
        }
        printf("%u interval cases, maximum joint error %.8f, moment error %.8f rad\n", count, worst,
               worstMoment);
    }

    void clear(VkCommandBuffer cmd, VkExtent2D extent) {
        VkClearAttachment background{VK_IMAGE_ASPECT_COLOR_BIT};
        background.clearValue.color.float32[3] = -17;
        VkClearRect full{{{}, extent}, 0, 1};
        vkCmdClearAttachments(cmd, 1, &background, 1, &full);
    }

    void batch(Study v, int offset, int samples) {
        auto cmd = gpu.begin();
        vkCmdBindIndexBuffer(cmd, mesh.handle, first, VK_INDEX_TYPE_UINT32);
        beginDrawing(cmd, &sheetImage, &sheetDepth, true);
        clear(cmd, sheet);
        // Cover every pixel's entire exposure interval in physical time.
        // Each tile contains an independent instantaneous mesh rendering.
        double half = std::tan(.5 * rad(v.fov));
        double span = v.seconds + 2. * std::abs(v.scan) * half;
        reference.bind(cmd, 0, &params);
        for (int i = 0; i < supersamples; i++) {
            int x = (i % tiles) * size, y = (i / tiles) * size;
            VkViewport vp{float(x), float(y), size, size, 0, 1};
            VkRect2D rect{{x, y}, dims};
            vkCmdSetViewport(cmd, 0, 1, &vp);
            vkCmdSetScissor(cmd, 0, 1, &rect);
            Push p = params;
            double t = ((offset + i + .5) / samples - .5) * span;
            p.rotors.x = float(rad(v.phase) + v.rpm * pi / 30. * t);
            p.rotors.y = float(wyvern::rearOffset - p.rotors.x);
            // Hammersley in (time, X, Y), independent of the production
            // spatial filter and independent of application frame pacing.
            auto jitter = [&](int base) {
                double a = 0, b = 1. / base;
                for (int n = offset + i + 1; n > 0; n /= base, b /= base) {
                    a += (n % base) * b;
                }
                return float((2 * a - 1.) / size);
            };
            p.controls.x = jitter(2);
            p.controls.y = jitter(3);
            vkCmdPushConstants(cmd, reference.layout, reference.stages, 0, sizeof(p), &p);
            vkCmdDrawIndexed(cmd, model.hull, 1, 0, 0, 0);
        }
        vkCmdEndRendering(cmd);
        sheetImage.transition(cmd, sampled);
        ideal.transition(cmd, storeOnly);
        F4 timing{float(half), float(v.scan * samples / span), float(samples * .5 - offset),
                  float(v.seconds * samples * .5 / span)};
        reduce.bind(cmd, 0, &timing);
        vkCmdDispatch(cmd, size / 8, size / 8, 1);
        ideal.readback(cmd, copy);
        gpu.finish(cmd);
        auto pixels = static_cast<Pixel *>(copy.ptr);
        float weight = float((span / v.seconds) * supersamples / samples);
        for (int i = 0; i < size * size; ++i) {
            auto &a = dense[i];
            a.x += float(pixels[i].r) * weight;
            a.y += float(pixels[i].g) * weight;
            a.z += float(pixels[i].b) * weight;
            a.w += float(pixels[i].a) * weight;
        }
    }

    void calculate(Study v, int batches, int diagnostic) {
        dense.assign(size * size, {});
        select(v);
        if (diagnostic == 2 && v.eye.y < centre.y) {
            static_cast<Uniform *>(scene.ptr)->sun.y *= -1;
        }
        params.controls.w = float(diagnostic);
        for (int i = 0; i < batches; ++i) {
            batch(v, i * supersamples, batches * supersamples);
        }
        auto cmd = gpu.begin();
        vkCmdBindIndexBuffer(cmd, mesh.handle, first, VK_INDEX_TYPE_UINT32);
        beginDrawing(cmd, &test, &testDepth, true);
        clear(cmd, dims);
        occlude.bind(cmd, 0, &params);
        vkCmdDrawIndexed(cmd, model.hull - model.endRotors, 1, model.endRotors, 0, 0);
        Push shutter = params;
        shutter.controls = rotors.shape;
        shutter.controls.w = float(diagnostic);
        shutter.instruments = {float(wyvern::frontRotor), float(wyvern::rearRotor), 1.884f,
                               1.f / size};
        mask.bind(cmd, 0, &shutter);
        vkCmdDraw(cmd, 12 * 16, 2, 0, 0);
        vkCmdEndRendering(cmd);
        test.readback(cmd, actual);
        gpu.finish(cmd);
    }

    void shadow(int batches, bool focus) {
        // The probe receiver is a plane perpendicular to the sun, behind
        // the complete spinning assembly. The shaft casts a static shadow.
        Pass shade;
        auto u = uniform(scene, stride);
        shade.compute(gpu, "rotorview-shadow.comp", {u, texture(map, gpu.nearest), output(ideal)},
                      sizeof(Push));
        printf("Shadow map %u, %d shutter samples, core and motion filters\n", map.extent.width,
               batches * supersamples);
        auto evaluate = [&](Study v) {
            dense.assign(size * size, {});
            select(v, 1, true);
            params.controls.w = -1;
            params.instruments = {float(centre.y), 4.5f, float(focus), 0};
            params.engine.w = focus ? 3 : 2;
            for (int i = 0; i < batches; ++i) {
                batch(v, i * supersamples, batches * supersamples);
            }
            auto cmd = gpu.begin();
            params.engine.w = focus ? 3 : 1;
            beginDrawing(cmd, nullptr, &map, true);
            vkCmdBindIndexBuffer(cmd, mesh.handle, first, VK_INDEX_TYPE_UINT32);
            stationary.bind(cmd, 0, &params);
            vkCmdDrawIndexed(cmd, model.hull - model.endRotors, 1, model.endRotors, 0, 0);
            rotors.cast(cmd, 0, &params);
            vkCmdEndRendering(cmd);
            map.transition(cmd, sampled);
            ideal.transition(cmd, storeOnly);
            params.engine.w = 1;
            shade.bind(cmd, 0, &params);
            vkCmdDispatch(cmd, size / 8, size / 8, 1);
            ideal.readback(cmd, actual);
            gpu.finish(cmd);
            double area = 0, base = 0, filtered = 0, error = 0, adjusted = 0;
            for (int i = 0; i < size * size; ++i) {
                double ref = dense[i].x;
                Pixel sample = static_cast<Pixel *>(actual.ptr)[i];
                double core = double(sample.r) - ref, wide = double(sample.g) - ref;
                if (!(sample.g >= 0. && sample.g <= 1.001)) {
                    throw std::runtime_error("Invalid shadow");
                }
                area += ref;
                base += core * core;
                filtered += wide * wide;
                error += std::abs(core);
                adjusted += std::abs(wide);
            }
            printf("%-10s %.5f -> %.5f RMS    %.4f -> %.4f area L1\n", v.name, sqrt(base) / size,
                   sqrt(filtered) / size, error / area, adjusted / area);
            if (!(area > 1. && filtered <= base * 1.05)) {
                throw std::runtime_error("Shadow filter regression");
            }
        };
        if (focus) {
            for (double shutter : {.000396, 1. / 120.}) {
                printf("Cockpit shadow map, %.3f ms shutter\n", shutter * 1000.);
                evaluate({"axial", centre + V3{0, 6, .24}, 60.44, shutter, 13});
                evaluate({"diagonal", centre + V3{-.38, 6, .27}, 60.44, shutter, 36});
                evaluate({"raised", centre + V3{.7, 6, .6}, 60.44, shutter, 175});
                evaluate({"partial", centre + V3{.35, 6, 1.55}, 60.44, shutter, 13});
            }
        } else {
            for (unsigned i : {0u, 5u, 7u, 9u, 10u, 11u, 12u, 13u, 14u, 15u}) {
                evaluate(studies[i]);
            }
        }
    }

    void compareResponse(Study v, int diagnostic) {
        double occupied = 0, squared = 0, total = 0, maxError = 0, outer = 0, outerError = 0;
        int worst = 0;
        auto lens = static_cast<Uniform *>(scene.ptr)->lens;
        for (int i = 0; i < size * size; i++) {
            auto a = dense[i];
            auto b = static_cast<Pixel *>(actual.ptr)[i];
            V3 difference = a.xyz() - V3{double(b.r), double(b.g), double(b.b)};
            double delta = length(difference);
            if (!std::isfinite(delta) || b.a != -17.) {
                throw std::runtime_error("Invalid blade response");
            }
            total += delta;
            squared += delta * delta;
            occupied += a.w;
            if (delta > maxError) {
                maxError = delta;
                worst = i;
            }
            if (delta > 0. || a.w > 0.) {
                V3 ray = lens.ray((2. * (i % size) + 1.) / size - 1.,
                                  (2. * (i / size) + 1.) / size - 1.);
                V3 m = v.eye - V3{0, wyvern::frontRotor, 0},
                   n = v.eye - V3{0, wyvern::rearRotor, 0};
                if (std::min(norm2(cross(m, ray)), norm2(cross(n, ray))) >= .60 * .60) {
                    outerError += delta;
                    outer += a.w;
                }
            }
        }
        printf("%-10s %.6f L1 %.6f RMS %.6f max at %3d,%3d %.6f outer\n", v.name, total / occupied,
               sqrt(squared / occupied), maxError, worst % size, worst / size,
               outerError / std::max(1., outer));
        if (!(occupied > 1. && total / occupied < (diagnostic == 1 ? .18 : .30))) {
            throw std::runtime_error(
                "Integrated blade response differs from the rotating triangles");
        }
    }

    double compare(Study v) {
        double sum = 0, trial = 0, absError = 0, rowError = 0, squared = 0, maximum = 0, tips = 0,
               tipError = 0;
        int worst = 0;
        double rootError = 0, rootArea = 0;
        auto lens = static_cast<Uniform *>(scene.ptr)->lens;
        for (int i = 0; i < size * size; i++) {
            auto idealPixel = dense[i];
            Pixel sample = static_cast<Pixel *>(actual.ptr)[i];
            double a = double(idealPixel.x) + double(idealPixel.y);
            double b = double(sample.r) + double(sample.g);
            double d = std::abs(a - b);
            if (!std::isfinite(b) || b > 1.002 || b < 0. || sample.a != -17) {
                throw std::runtime_error("Invalid propeller coverage or HDR depth");
            }
            if (d > 0. || a > 0.) {
                V3 ray = lens.ray((2. * (i % size) + 1.) / size - 1.,
                                  (2. * (i / size) + 1.) / size - 1.);
                V3 m = v.eye - V3{0, wyvern::frontRotor, 0},
                   n = v.eye - V3{0, wyvern::rearRotor, 0};
                if (std::min(norm2(cross(m, ray)), norm2(cross(n, ray))) < .60 * .60) {
                    rootError += d;
                    rootArea += a;
                }
            }
            if (d > maximum) {
                maximum = d;
                worst = i;
            }
            absError += d;
            squared += d * d;
            sum += a;
            trial += b;
            rowError += std::abs(double(idealPixel.x) - double(sample.r)) +
                        std::abs(double(idealPixel.y) - double(sample.g));
            tips += double(idealPixel.z);
            tipError += std::abs(double(idealPixel.z) - double(sample.b));
        }
        if (!(sum > 1. && trial > 1.)) {
            throw std::runtime_error("Empty rotor rendering");
        }
        printf("%-10s %7.1f %7.1f %+7.2f %% | %6.2f %% %6.2f %% %6.2f %% | %.5f %.3f @ %3d,%3d | "
               "%4.1f%% root %4.1f%% outer\n",
               v.name, sum, trial, 100 * (trial / sum - 1), 100 * absError / sum,
               100 * rowError / sum, 100 * tipError / std::max(1., tips), sqrt(squared) / size,
               maximum, worst % size, worst / size, 100 * rootError / absError,
               100 * (absError - rootError) / std::max(1., sum - rootArea));
        // Distinguish the very small projected disc, where one pixel can
        // change the integrated area by several percent. At normal camera
        // distances also bound row ordering and the narrow yellow tip.
        bool small = sum < 100.;
        double axial = std::abs(unit(v.eye - centre).y);
        double limit =
            small ? .16 : (axial < .35 ? .065 : (axial > .85 && v.seconds < .001 ? .025 : .05));
        if (!(absError / sum < limit && std::abs(trial / sum - 1.) < (small ? .12 : .03) &&
              rowError / sum < limit * 1.7 && tipError < std::max(1., tips) * .27)) {
            throw std::runtime_error("Blade coverage differs from the rotating triangles");
        }
        return absError / sum;
    }

    void timing(Study v, int count, std::string_view mode) {
        bool empty = mode == "empty", focus = mode == "focus", scoped = mode == "scoped" || focus;
        constexpr VkExtent2D viewport{1920, 1080};
        select(v, 16. / 9., focus);
        Frames frames;
        frames.create(gpu, true);
        Image target, z;
        target.create(gpu, viewport, hdr, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
        z.create(gpu, viewport, depth, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
        std::vector<double> cast, draw, shaftCast, shaftDraw, transition;
        for (auto *table : {&cast, &draw, &shaftCast, &shaftDraw, &transition}) {
            table->reserve(count);
        }
        auto collect = [&](Frame &slot) {
            if (slot.report.count != (scoped ? 6u : 3u)) {
                throw std::runtime_error("Missing timestamp");
            }
            if (scoped) {
                shaftCast.push_back(slot.report.ms[1]);
                transition.push_back(slot.report.ms[3]);
                shaftDraw.push_back(slot.report.ms[4]);
            }
            cast.push_back(slot.report.ms[scoped ? 2 : 1]);
            draw.push_back(slot.report.ms[scoped ? 5 : 2]);
        };
        constexpr int warm = 30;
        for (int i = 0; i < warm + count; i++) {
            auto &slot = frames.slots[i % framesInFlight];
            slot.wait();
            if (i >= warm + int(framesInFlight)) {
                collect(slot);
            }
            auto cmd = slot.begin();
            Push p = params;
            double angle = rad(v.phase) + i * .213;
            p.rotors.x = float(std::remainder(angle, 2 * pi));
            p.rotors.y = float(wyvern::rearOffset - p.rotors.x);
            p.engine.w = focus ? 3 : 1;
            beginDrawing(cmd, &target, &z, true);
            clear(cmd, viewport);
            vkCmdEndRendering(cmd);
            slot.mark("clear");
            beginDrawing(cmd, nullptr, &map, true);
            // In the game the blade draws come after an opaque caster or
            // airframe in the same rendering scope. Measure that ordering
            // separately to distinguish first-draw and attachment costs.
            if (scoped) {
                vkCmdBindIndexBuffer(cmd, mesh.handle, first, VK_INDEX_TYPE_UINT32);
                stationary.bind(cmd, slot.index, &p);
                vkCmdDrawIndexed(cmd, model.hull - model.endRotors, 1, model.endRotors, 0, 0);
                slot.mark("shaft cast");
            }
            if (!empty) {
                rotors.cast(cmd, slot.index, &p);
            }
            if (scoped) {
                slot.mark("rotor cast");
            }
            vkCmdEndRendering(cmd);
            map.transition(cmd, sampled);
            slot.mark(scoped ? "transition" : "cast");
            beginDrawing(cmd, &target, &z, false);
            p.engine.w = 0;
            if (scoped) {
                occlude.bind(cmd, slot.index, &p);
                vkCmdDrawIndexed(cmd, model.hull - model.endRotors, 1, model.endRotors, 0, 0);
                slot.mark("shaft draw");
            }
            if (!empty && !focus) {
                rotors.draw(cmd, slot.index, &p, viewport.height);
            }
            vkCmdEndRendering(cmd);
            slot.mark("draw");
            slot.submit();
        }
        frames.drain();
        for (auto &slot : frames.slots) {
            collect(slot);
        }
        auto report = [&](const char *name, std::vector<double> &times) {
            std::sort(times.begin(), times.end());
            auto percentile = [&](int p) { return times[(times.size() - 1) * p / 100]; };
            printf("%-10s %-5s %.4f / %.4f / %.4f ms (%zu samples)\n", v.name, name, percentile(50),
                   percentile(95), percentile(99), times.size());
        };
        if (scoped) {
            report("z0", shaftCast);
        }
        report("cast", cast);
        if (scoped) {
            report("end", transition);
            if (focus) {
                return;
            }
            report("rgb0", shaftDraw);
        }
        report("draw", draw);
    }
};
} // namespace

int main(int argc, char **argv) try {
    std::string_view mode = argc > 1 ? argv[1] : "all";
    Work w;
    w.create(mode == "focus" || mode == "focus-shadow");
    if (mode == "intervals") {
        w.intervals();
    } else if (mode == "time" || mode == "empty" || mode == "scoped" || mode == "focus") {
        int samples = argc > 2 ? std::atoi(argv[2]) : 90;
        if (samples < 4 || samples > 2000) {
            throw std::runtime_error("Expected four to 2000 timing samples");
        }
        if (mode == "focus") {
            // The test eye determines only the directional light here.
            // Measure a nearly axial sun, a grazing overlap and a clear sky.
            for (double shutter : {.000396, 1. / 120.}) {
                printf("2048 D16 cockpit map, %.3f ms shutter\n", shutter * 1000.);
                w.timing({"axial", centre + V3{0, 6, .24}, 60.44, shutter, 13}, samples, mode);
                w.timing({"partial", centre + V3{.35, 6, 1.55}, 60.44, shutter, 13}, samples, mode);
                w.timing({"clear", centre + V3{4, 5, 3}, 60.44, shutter, 13}, samples, mode);
            }
            return 0;
        }
        for (auto v : {studies[3], studies[4], studies[5], studies[8], studies[10]}) {
            v.fov = 60.44;
            w.timing(v, samples, mode);
        }
        w.timing({"tiny", {0, -280, 10}, 60.44, .000396, 16}, samples, mode);
    } else {
        if (mode == "all") {
            w.intervals();
        }
        int diagnostic = mode == "normals" ? 1 : (mode == "response" ? 2 : 0);
        int batches = argc > 2 ? std::atoi(argv[2]) : (mode == "scan" ? 10 : 1);
        if (batches < 1 || batches > 16) {
            throw std::runtime_error("Expected one to sixteen batches");
        }
        if (mode == "shadow" || mode == "focus-shadow") {
            w.shadow(batches, mode == "focus-shadow");
            return 0;
        }
        printf("%d shutter samples, %s\n", batches * supersamples,
               diagnostic == 1 ? "encoded normals"
                               : (diagnostic == 2 ? "surface response" : "coverage"));
        if (!diagnostic) {
            puts("view           ref  approx     bias   | area L1    rows L1   tips L1   | RMSE   "
                 "worst location");
        }
        bool found = false;
        for (auto v : studies) {
            if (mode == "scan") {
                // Both directions, cockpit, wing, oblique, open shutter, distant.
                std::string_view view = v.name;
                if (view != "axis" && view != "eye" && view != "port" && view != "oblique" &&
                    view != "nd-eye" && view != "distant") {
                    continue;
                }
                v.scan = Sensor::scanSeconds;
            } else if (!diagnostic && mode != "all" && mode != v.name) {
                continue;
            }
            found = true;
            w.calculate(v, batches, diagnostic);
            if (diagnostic) {
                w.compareResponse(v, diagnostic);
            } else {
                w.compare(v);
            }
        }
        if (!found) {
            throw std::runtime_error("Unknown view");
        }
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
