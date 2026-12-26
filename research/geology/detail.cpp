// Controlled material views, each ending ten metres above the terrain atlas.
#include "png.hpp"
#include "renderer.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace fly;
constexpr VkExtent2D extent{960, 544};

struct Pose {
    int x, y;
    double heading, pitch;
};

struct Station {
    const char *type;
    Pose fjord, olden;
};

// One paired sample per material class, selected from survey channels
// and local gradient. These positions are used only for measurement.
constexpr Station sites[]{
    {"cliff", {-7320, -5140, 156.9556, -4}, {3590, 6410, -82.0496, -4}},
    {"bench", {-7680, -5720, 84.3807, -27}, {3890, 5810, -20.5042, -27}},
    {"moss", {-6060, -6450, -27.4296, -29}, {4840, 6050, 120.6706, -29}},
    {"turf", {-6470, -5030, -68.5870, -27}, {4310, 6650, -67.9769, -27}},
    {"patch", {-9540, -5690, -129.5597, -30}, {3490, 4870, -96.5906, -30}},
    {"firn", {-7110, -5410, 15.6437, -22}, {3490, 6100, -101.5650, -22}},
    {"wall", {-6760, -5520, -115.8870, 0}, {1810, 3980, -48.9251, 0}},
    {"slope", {-7060, -6510, 156.8109, -18}, {4000, 5970, -52.2755, -18}},
};

// High-band deviation in 8-bit display luma, measured below the sky.
// The crop and Gaussian are identical for every pose and material.
double detail(const Buffer &image) {
    constexpr int width = int(extent.width) - 82;
    constexpr int height = int(extent.height) - 135;
    const auto *rgba = static_cast<const uint8_t *>(image.ptr);
    std::vector<double> y(width * height), row(y.size());
    std::array<double, 7> kernel{};
    double sum = 0.;
    for (int k = -3; k <= 3; k++) {
        kernel[k + 3] = std::exp(-.5 * k * k / (.84 * .84));
        sum += kernel[k + 3];
    }
    for (double &weight : kernel) {
        weight /= sum;
    }
    for (int j = 0; j < height; j++) {
        for (int i = 0; i < width; i++) {
            const auto *p = rgba + 4 * ((j + 123) * extent.width + i + 41);
            y[j * width + i] = double((19595 * p[0] + 38470 * p[1] + 7471 * p[2] + 32768) >> 16);
        }
    }
    auto reflect = [](int p, int n) { return p < 0 ? -1 - p : p >= n ? 2 * n - 1 - p : p; };
    for (int j = 0; j < height; j++) {
        for (int i = 0; i < width; i++) {
            for (int k = -3; k <= 3; k++) {
                row[j * width + i] += kernel[k + 3] * y[j * width + reflect(i + k, width)];
            }
        }
    }
    double mean = 0., second = 0.;
    for (int j = 0; j < height; j++) {
        for (int i = 0; i < width; i++) {
            double delta = y[j * width + i];
            for (int k = -3; k <= 3; k++) {
                delta -= kernel[k + 3] * row[reflect(j + k, height) * width + i];
            }
            mean += delta;
            second += delta * delta;
        }
    }
    mean /= y.size();
    return std::sqrt(std::max(0., second / y.size() - mean * mean));
}
} // namespace

int main(int argc, char **argv) try {
    if (argc > 2) {
        throw std::runtime_error("surface-detail [image-directory]");
    }
    if (argc == 2) {
        std::filesystem::create_directories(argv[1]);
    }
    Gpu gpu;
    gpu.open();
    Buffer capture;
    capture.create(gpu, 4ull * extent.width * extent.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                   true);
    std::array<double, std::size(sites)> scores{};
    for (bool olden : {false, true}) {
        std::string region = olden ? "olden" : "fjord";
        std::string file = "assets/" + region + ".efh";
        const char *path = file.c_str();
        Terrain field;
        field.load({&path, 1}, 1);
        Renderer renderer;
        renderer.create(gpu, field, extent);
        for (size_t i = 0; i < std::size(sites); i++) {
            auto pose = olden ? sites[i].olden : sites[i].fjord;
            Point eye{double(pose.x), double(pose.y), field.elevation(pose.x, pose.y) + 10.};
            Scene state;
            state.weather.cover = 0.;
            state.light.sun = orientation(rad(pose.heading + 165.), rad(55.)).forward;
            state.sensor.automatic = true;
            state.temporal = true;
            state.camera.axes = orientation(rad(pose.heading), rad(pose.pitch), 0.);
            state.camera.verticalFov = rad(59.);
            renderer.optics.reset();
            for (int j = 0; j < 12; j++) {
                state.camera.eye = eye + V3{-.084, .04, .02} * (j - 11);
                state.time = .0625 + j / 120.;
                auto cmd = gpu.begin();
                renderer.record(cmd, j % 2, field, state);
                if (j == 11) {
                    renderer.final.readback(cmd, capture);
                }
                gpu.finish(cmd);
            }
            auto name = region + "-" + sites[i].type;
            double score = detail(capture);
            printf("%-13s  %7.2f m  %6.3f codes\n", name.c_str(), eye.z, score);
            scores[i] += .5 * score;
            if (argc == 2) {
                auto out = std::filesystem::path(argv[1]) / (name + ".png");
                savePng(out.c_str(), extent, capture);
            }
        }
    }
    for (size_t i = 0; i < scores.size(); i++) {
        printf("%-13s  %6.3f codes\n", sites[i].type, scores[i]);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
