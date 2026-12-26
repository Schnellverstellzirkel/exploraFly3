// Offscreen probe of the actual terrain renderer. The readback is for
// measurement only. Photographs are never bound to the renderer.
#include "relief.hpp"
#include "frames.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string_view>

namespace {
using namespace fly;
using Clock = std::chrono::steady_clock;

void loadWide(Terrain &field, const char *path) {
    field.origin = {346400 - 420440, 6874000 - 6895000, 0};
    field.width = field.height = 8192;
    field.values.resize(field.width * field.height);
    auto file = std::fopen(path, "rb");
    if (!file) {
        throw std::runtime_error("Run horizon.py before wide-field testing");
    }
    auto count = std::fread(field.values.data(), sizeof(uint16_t), field.values.size(), file);
    bool extra = std::fgetc(file) != EOF;
    if (std::fclose(file) || extra || count != field.values.size()) {
        throw std::runtime_error("Unexpected wide terrain size");
    }
}

void distribution(const char *label, std::vector<double> &values) {
    std::sort(values.begin(), values.end());
    auto at = [&](double p) { return values[std::lround((values.size() - 1) * p)]; };
    std::printf("%s µs · median %.2f · p95 %.2f · p99 %.2f\n", label, at(.5), at(.95), at(.99));
}
} // namespace

int main(int argc, char **argv) try {
    using namespace fly;
    if (argc < 10 || argc > 12) {
        throw std::invalid_argument("bank-depth MAP OUT x y z heading pitch bank vfov [density [samples]]");
    }
    const char *path = argv[1];
    Terrain field;
    if (std::string_view(path).ends_with(".r16")) {
        loadWide(field, path);
    } else {
        field.loadSurvey(path);
    }
    auto value = [&](int i) {
        char *end{};
        double x = std::strtod(argv[i], &end);
        if (!end || end == argv[i] || *end || !std::isfinite(x)) {
            throw std::invalid_argument("Invalid camera parameter");
        }
        return x;
    };
    Camera eye{{value(3), value(4), value(5)},
               orientation(rad(value(6)), rad(value(7)), rad(value(8))),
               rad(value(9))};
    double density = argc > 10 ? value(10) : 320.;
    double samples = argc > 11 ? value(11) : 1.;
    if (samples < 1 || samples > 10000 || std::floor(samples) != samples) {
        throw std::invalid_argument("Invalid sample count");
    }
    constexpr VkExtent2D extent{719, 1280};
    Gpu gpu;
    gpu.open();
    Relief relief;
    relief.create(gpu, field);
    Image depth;
    depth.create(gpu, extent, VK_FORMAT_D32_SFLOAT,
                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    Buffer copy;
    constexpr size_t pixels = size_t(extent.width) * extent.height;
    copy.create(gpu, pixels * sizeof(float), VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Frame frame;
    frame.create(gpu, 0);
    int patches{};
    std::vector<double> cpuTime, gpuTime;
    for (int i = samples == 1 ? 0 : -40; i < samples; ++i) {
        auto cmd = frame.begin();
        auto start = Clock::now();
        patches = relief.draw(cmd, 0, field, depth, eye, density);
        auto end = Clock::now();
        frame.mark("terrain");
        frame.submit();
        frame.wait();
        if (i >= 0) {
            cpuTime.push_back(std::chrono::duration<double, std::micro>(end - start).count());
            if (frame.report.count) {
                gpuTime.push_back(frame.report.ms[0] * 1000.);
            }
        }
    }
    if (samples > 1) {
        distribution("CPU record", cpuTime);
        if (!gpuTime.empty()) {
            distribution("GPU draw", gpuTime);
        }
    }
    auto cmd = gpu.begin();
    depth.readback(cmd, copy);
    gpu.finish(cmd);
    auto out = std::fopen(argv[2], "wb");
    if (!out) {
        throw std::runtime_error("Cannot open depth result");
    }
    auto count = std::fwrite(copy.ptr, sizeof(float), pixels, out);
    if (std::fclose(out) || count != pixels) {
        throw std::runtime_error("Short depth readback");
    }
    std::printf("%d terrain patches · %.1f m clearance · terrain adapted from ©Kartverket\n",
                patches, eye.eye.z - field.ground(eye.eye));
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
