// Display-referred comparison at a fixed shading rate. No profile timers
// here as the reference intentionally uses synchronous GPU readback.
#include "renderer.hpp"
#include "views.hpp"
#include "wyvern.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <vector>

using namespace fly;

namespace {
using Plane = std::vector<float>;
constexpr int count = 8, warm = 16;

Scene trajectory(int mode, int frame) {
    auto state = reference("vatn").scene;
    if (mode == 0) {
        return state;
    }
    if (mode >= 6) {
        state = Scene{};
        state.weather.cover = .4;
        state.light = {orientation(rad(193.1), rad(51.4)).forward, 9.35};
        state.density = 168;
        state.time = 1. + frame / 120.;
        auto &eye = state.camera;
        if (mode == 6) {
            eye.eye = {290.91720, -18738.34364, 25.61336};
            eye.axes = orientation(rad(47.71912), rad(9.41393), 0.);
            eye.verticalFov = rad(17.6);
        } else if (mode == 7) {
            eye.eye = {4207.73422, -15176.70262, 903.35669};
            eye.axes = orientation(rad(47.71912), rad(9.41393), 0.);
            eye.verticalFov = rad(41.);
        } else {
            eye.eye = {290.91720, -18738.34364, 25.61336};
            eye.axes = orientation(rad(83.702405), rad(1.540550), rad(-.776558));
            eye.verticalFov = rad(35.301003);
        }
        eye.eye += unit(V3{eye.axes.right.x, eye.axes.right.y, 0}) * (92. * frame / 120.);
        return state;
    }
    double degrees = double(frame);
    double dt = frame / 180.;
    state.time = 3. + dt;
    auto &camera = state.camera;
    if (mode == 1) {
        camera.eye += V3{76, 151, -12} * dt;
        camera.axes = orientation(rad(-2.39 - .058 * degrees), rad(-33.62 + .033 * degrees),
                                  rad(3.77 + .18 * degrees));
        return state;
    }
    camera.eye = {-4400, 9230, 59};
    camera.eye += V3{123, -55, 2} * dt;
    camera.axes = orientation(rad(113), rad(-3), 0);
    camera.verticalFov = rad(52);
    state.light = {orientation(rad(175), rad(19)).forward, 12};
    state.density = 168;
    if (mode == 2 || mode == 3) {
        auto &body = state.aircraft;
        body.visible = true;
        body.frontAngle = rad(18 + 7. * degrees);
        body.rearAngle = rad(42) - body.frontAngle;
        body.axes = orientation(rad(150 + .05 * degrees), rad(10), rad(20 + .23 * degrees));
        body.centre = camera.eye;
        if (mode == 2) {
            camera.eye = body.centre - camera.axes.forward * 24 + camera.axes.right * (80. * dt);
        } else {
            body.cockpit = true;
            body.axes = orientation(rad(113 + .13 * degrees), rad(-3), rad(.31 * degrees));
            camera = {body.centre + body.axes.world(wyvern::eye), body.axes, rad(65), .035};
        }
    } else if (mode == 4) {
        state.light.sun = orientation(rad(114), rad(10)).forward;
        camera.axes = orientation(rad(113 + .17 * degrees), rad(-3), rad(.29 * degrees));
    } else if (mode == 5) {
        camera.axes = orientation(rad(113 + 1.7 * degrees), rad(-3), rad(1.2 * degrees));
    }
    return state;
}

struct Error {
    double sum{}, edge{}, diff{};
    size_t pixels{}, edges{}, temporal{};
    std::array<size_t, 256> histogram{};
    Plane last;

    void add(const Plane &luma, const Plane &oracle, int width) {
        bool haveLast = !last.empty();
        if (!haveLast) {
            last.resize(oracle.size());
        }
        for (size_t i = 0; i < luma.size(); ++i) {
            double e = luma[i] - oracle[i];
            sum += e * e;
            ++pixels;
            histogram[std::min(255, int(std::round(std::abs(e))))]++;
            if (i >= size_t(width) && i % width) {
                auto dx = oracle[i] - oracle[i - 1];
                auto dy = oracle[i] - oracle[i - width];
                if (dx * dx + dy * dy > 12 * 12) {
                    edge += e * e;
                    ++edges;
                }
            }
            if (haveLast) {
                diff += (e - last[i]) * (e - last[i]);
                ++temporal;
            }
            last[i] = float(e);
        }
    }

    void report(const char *label) const {
        int p99 = 0;
        size_t scanned = histogram.front();
        while (scanned < .99 * pixels && p99 < 255) {
            scanned += histogram[++p99];
        }
        printf("%8s  %7.3f  %7.3f  %7.3f  %4d  (%zu edges)\n", label, std::sqrt(sum / pixels),
               std::sqrt(edge / std::max<size_t>(1, edges)), std::sqrt(diff / temporal), p99,
               edges);
    }
};

float eotf(double v) {
    return float(v < .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4));
}

float oetf(double v) {
    return float(255 * (v < .0031308 ? 12.92 * v : 1.055 * std::pow(v, 1. / 2.4) - .055));
}

void compare(Renderer &renderer, const Gpu &gpu, const Terrain &field, int mode, int side) {
    VkExtent2D size = renderer.final.extent;
    size_t n = size.width * size.height;
    Buffer copy;
    copy.create(gpu, n * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto render = [&](Scene s, bool read = true) {
        auto cmd = gpu.begin();
        renderer.record(cmd, 0, field, s);
        if (read) {
            renderer.final.readback(cmd, copy);
        }
        gpu.finish(cmd);
        return static_cast<const unsigned char *>(copy.ptr);
    };

    auto luma = [&](const unsigned char *data) {
        Plane result(n);
        for (size_t i = 0; i < n; i++, data += 4) {
            if (data[3] != 255) {
                throw std::runtime_error("Invalid output alpha");
            }
            result[i] = .2126f * data[0] + .7152f * data[1] + .0722f * data[2];
        }
        return result;
    };
    std::array<Plane, count> temporal;
    renderer.optics.sampling.reset();
    for (int i = -warm; i < count; ++i) {
        auto s = trajectory(mode, i);
        s.temporal = true;
        auto data = render(s, i >= 0);
        if (i >= 0) {
            temporal[i] = luma(data);
        }
    }
    std::array<float, 256> decode;
    for (int i = 0; i < 256; ++i) {
        decode[i] = eotf(i / 255.);
    }
    Plane samples(n * 3);
    Error raw, resolved;
    for (int i = 0; i < count; ++i) {
        auto s = trajectory(mode, i);
        s.temporal = false;
        auto base = luma(render(s));
        std::fill(samples.begin(), samples.end(), 0);
        for (int j = 0; j < side * side; j++) {
            s.camera.offsetX = (2. * ((j % side + .5) / side) - 1.) / size.width;
            s.camera.offsetY = (2. * ((j / side + .5) / side) - 1.) / size.height;
            auto data = render(s);
            for (size_t k = 0; k < n; ++k, data += 4) {
                for (int c = 0; c < 3; c++) {
                    samples[3 * k + c] += decode[data[c]];
                }
            }
        }
        Plane oracle(n);
        for (size_t k = 0; k < n; ++k) {
            const float *p = samples.data() + 3 * k;
            auto channel = [&](int c) { return oetf(p[c] / (side * side)); };
            oracle[k] = .2126f * channel(0) + .7152f * channel(1) + .0722f * channel(2);
        }
        raw.add(base, oracle, size.width);
        resolved.add(temporal[i], oracle, size.width);
    }
    const char *names[] = {"static",   "ridge roll",   "flypast",    "cockpit",  "glint",
                           "fast pan", "distant face", "close face", "waterline"};
    printf("%s at %u x %u, %d spp\n", names[mode], size.width, size.height, side * side);
    puts("      Y'     RMSE     edge    delta   p99");
    raw.report("centred");
    resolved.report("resolve");
}
} // namespace

int main(int argc, char **argv) try {
    int mode = argc > 1 ? std::atoi(argv[1]) : -1;
    int side = argc > 2 ? std::atoi(argv[2]) : 4;
    int width = argc > 3 ? std::atoi(argv[3]) : 640;
    if (mode < -1 || mode > 8 || side < 2 || side > 16 || width < 64 || width > 3840) {
        throw std::runtime_error("optics-quality [mode(-1..8)] [grid(2..16)] [width(64..3840)]");
    }
    Terrain field;
    field.loadFjord();
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field,
                    {unsigned(width),
                     unsigned(mode == 8 ? std::lround(width * 758. / 2194.) : width * 9 / 16)});
    for (int j = 0; j < 9; ++j) {
        if (mode == j || (mode < 0 && j < 8)) {
            compare(renderer, gpu, field, j, side);
        }
    }
} catch (const std::exception &error) {

    std::fprintf(stderr, "%s\n", error.what());
    return 2;
}
