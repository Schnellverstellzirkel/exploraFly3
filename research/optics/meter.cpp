#include "probe.hpp"
#include "views.hpp"
#include "wyvern.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <vector>

using namespace fly;
using namespace fly::research;

namespace {
// Continuous, unquantized reference. Integrate exact partial boundary bins.
std::pair<double, double> desired(std::span<const F4> raw, double reference) {
    std::vector<float> stops;
    stops.reserve(raw.size());
    for (auto sample : raw) {
        double y = dot(sample.xyz(), {.2126, .7152, .0722});
        if (!std::isfinite(y)) {
            throw std::runtime_error("Invalid HDR");
        }
        stops.push_back(float(std::log2(std::clamp(y * reference, 1. / 2048., std::exp2(4.75)))));
    }
    std::sort(stops.begin(), stops.end());
    auto average = [&](double low, double high) {
        double lo = low * stops.size(), hi = high * stops.size(), result = 0;
        for (auto i = size_t(lo); i < hi; ++i) {
            double overlap = std::min(double(i + 1), hi) - std::max(double(i), lo);
            result += overlap * stops[i];
        }
        return result / (hi - lo);
    };
    double middle = average(.1, .9), bright = average(.96, .995);
    double white = bright - std::log2(18. / pi);
    // Independent numerical minimization of the bounded-slope loss.
    double lo = std::min(0., middle), hi = std::max(0., middle);
    auto derivative = [](double d) { return std::clamp(d, -1., 1.); };
    for (int i = 0; i < 48; ++i) {
        double z = .5 * (lo + hi);
        double slope = derivative(z) + derivative(z - middle) + derivative(z - white);
        if (slope < 0) {
            lo = z;
        } else {
            hi = z;
        }
    }
    double shift = std::clamp(std::max(.5 * (lo + hi), bright - std::log2(.8 * 9.6)), -3., 2.);
    double dark = average(.005, .04);
    // Find the least slope change that meets both broad tone constraints.
    double pivot = .5 * std::log2(18. / pi);
    lo = 0;
    hi = 2. / 3.;
    for (int i = 0; i < 48; ++i) {
        double a = .5 * (lo + hi);
        auto level = [&](double v) { return std::lerp(v - shift, pivot, a); };
        if (level(dark) < std::log2(.4 / pi) || level(middle) < std::log2(2. / pi)) {
            lo = a;
        } else {
            hi = a;
        }
    }
    double extent = (bright - dark - std::log2(9.)) / std::log2(5.);
    double weight = extent >= 1   ? 1
                    : extent <= 0 ? 0
                                  : 3 * extent * extent - 2 * extent * extent * extent;
    return {shift, hi * weight};
}

Scene shot(int i, bool extra) {
    Scene state;
    state.temporal = false;
    state.time = i / 60.;
    int phase = i / 8;
    double sun = (i % 8) * 10. - 2 + (extra ? 4.3 : 0);
    state.light.sun = orientation(rad(113), rad(sun)).forward;
    auto &camera = state.camera;
    camera.eye = {-4400, 9230, phase < 4 ? 71. : 2100.};
    double pitch = -10;
    double heading = 113;
    switch (phase) {
    case 0:
        break;
    case 1:
        pitch = sun;
        break;
    case 2:
        pitch = -30;
        heading += 90;
        break;
    case 3:
        pitch = -5;
        heading -= 180;
        break;
    case 4:
        pitch = 45;
        break;
    case 5:
        pitch = -60;
        break;
    case 6:
        pitch = -10;
        heading += 90;
        break;
    case 7:
        pitch = sun;
        break;
    case 8:
        pitch = -10;
        heading -= 90;
        break;
    }
    if (extra) {
        heading += 13. * std::sin(i * .753);
        pitch += 8. * std::sin(i * 2.45);
    }
    camera.axes = orientation(rad(heading), rad(pitch), rad(extra ? i * 41.3 : phase * 9));
    camera.verticalFov = actionFov(16. / 9.);
    if (phase >= 6) {
        auto &body = state.aircraft;
        body.visible = true;
        body.centre = camera.eye;
        body.axes = camera.axes;
        body.cockpit = phase < 8;
        camera.eye += body.axes.world(body.cockpit ? wyvern::eye : V3{.1, -8., 2.45});
        camera.nearPlane = .03;
    }
    return state;
}
} // namespace

int main(int argc, char **argv) try {
    uint32_t width = argc > 1 ? unsigned(std::atoi(argv[1])) : 640;
    if (width < 64 || width > 1920) {
        throw std::runtime_error("Width must be in [64,1920]");
    }
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    renderer.create(gpu, field, {width, width * 9 / 16});
    Buffer histogram;
    histogram.create(gpu, sizeof(LightMeter::Histogram), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass meter;
    meter.compute(gpu, "optics_meter.comp", {texture(renderer.hdr, gpu.linear), storage(histogram)},
                  sizeof(MeterRequest));
    Radiance readback;
    readback.create(gpu, renderer.hdr);
    std::vector<double> errors, tones;
    double tone2 = 0, wobble = 0;
    double square = 0, bias = 0;
    std::array<double, 3> other{};
    constexpr int variants[3][2] = {{21, 39}, {29, 23}, {27, 25}};
    for (int i = 0; i < 72; ++i) {
        auto state = shot(i, argc > 2);
        auto sky = renderer.sky.frame(state.camera, 16. / 9., state.light);
        LightMeter control;
        Sensor autoCamera{.automatic = true, .shutter = 1. / 120};
        auto base = control.advance(sky, autoCamera, nullptr, -1);
        float k = float(control.reference);
        auto cmd = gpu.begin();
        renderer.record(cmd, 0, field, state);
        MeterRequest request{k, 0};
        meter.bind(cmd, 0, &request);
        vkCmdDispatch(cmd, 1, 1, 1);
        readback.read(cmd);
        gpu.finish(cmd);
        LightMeter::Histogram samples;
        std::memcpy(samples.data(), histogram.ptr, sizeof(samples));
        uint32_t weight = 0;
        for (auto v : samples) {
            weight += v;
        }
        if (weight != 2048 * 1024) {
            throw std::runtime_error("Invalid sample weights");
        }
        auto camera = control.advance(sky, autoCamera, &samples, -1);
        auto [exact, amount] = desired(readback.values(), k);
        double toneError = camera.compression - amount;
        tones.push_back(std::abs(toneError));
        tone2 += toneError * toneError;
        wobble += toneError;
        double measured = std::log2(base.gain / camera.gain);
        double error = measured - exact;
        for (size_t variant = 0; variant < other.size(); ++variant) {
            int p = variants[variant][0], q = variants[variant][1];
            LightMeter::Histogram h{};
            for (int j = 0; j < 2048; ++j) {
                int x = j & 63, y = j >> 6;
                int u = int((x * 32 + ((p * y) & 31) + .5) * readback.dims.width / 2048);
                int v = int((y * 64 + ((q * x) & 63) + .5) * readback.dims.height / 2048);
                auto rgb = readback.values()[u + v * readback.dims.width].xyz();
                double z = std::max(.0001, k * dot(rgb, {.2126, .7152, .0722}));
                double value = std::clamp(44 + 4 * std::log2(z), 0., 63.);
                int left = int(value);
                int t = int((value - left) * 1024 + .5);
                h[left] += 1024 - t;
                h[std::min(left + 1, 63)] += t;
            }
            auto c = control.advance(sky, autoCamera, &h, -1);
            double diff = std::log2(base.gain / c.gain) - exact;
            other[variant] += diff * diff;
        }
        printf("pose %d, sun %5.1f, correction %8.4f, exact %8.4f, error %8.4f EV, strength "
               "%.5f/%.5f diff %.5f\n",
               i / 8, deg(std::asin(state.light.sun.z)), measured, exact, error, camera.compression,
               amount, toneError);
        errors.push_back(std::abs(error));
        square += error * error;
        bias += error;
    }
    std::sort(errors.begin(), errors.end());
    std::sort(tones.begin(), tones.end());
    auto n = errors.size();
    for (size_t v = 0; v < other.size(); ++v) {
        printf("CPU Latin %d,%d RMS %.6f EV\n", variants[v][0], variants[v][1],
               std::sqrt(other[v] / n));
    }
    printf("Error EV, bias %.6f RMS %.6f p50 %.6f p95 %.6f max %.6f\n", bias / n,
           std::sqrt(square / n), errors[n / 2], errors[size_t(.95 * n)], errors.back());
    printf("Error compression, bias %.6f RMS %.6f p50 %.6f p95 %.6f max %.6f\n", wobble / n,
           std::sqrt(tone2 / n), tones[n / 2], tones[size_t(.95 * n)], tones.back());
} catch (const std::exception &error) {

    std::fprintf(stderr, "%s\n", error.what());
    return 2;
}
