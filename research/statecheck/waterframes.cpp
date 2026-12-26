// Fixed-flight captures and frame timings through the shipping renderer.
// One scenario per invocation keeps the shared GPU queue responsive.
#include "png.hpp"
#include "renderer.hpp"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string>

namespace {
using namespace fly;

struct View {
    const char *name;
    Point eye;
    double heading, pitch, roll, fov, sunHeading, sunHeight;
};

constexpr View views[]{
    {"lake", {4315, 2500, 7}, 189, -8, 0, 55, 188, 12},
    {"flyby", {4500, 2820, 32}, 192, -7, 23, 54, 193, 51},
    {"ocean", {22500, 18000, 7}, 93, -6, 0, 51, 93, 13},
    {"offshore", {22300, 18000, 500}, 93, -44, 0, 54, 132, 19},
    {"down", {22300, 18000, 15}, 93, -48, 0, 54, 119, 38},
    {"river", {8830, -8270, 31}, 18, -12, -19, 56, 145, 57},
};

void report(const char *label, std::vector<double> data) {
    std::sort(data.begin(), data.end());
    size_t n = data.size();
    if (n) {
        std::printf("  %s %.4f/%.4f/%.4f", label, data[n / 2], data[95 * n / 100],
                    data[99 * n / 100]);
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 3 || argc > 7) {
        std::fprintf(stderr, "waterframes output-folder view [wind [count [time [scale]]]]\n");
        return 1;
    }
    const char *path =
        std::strcmp(argv[2], "river") == 0 ? "assets/canyon.efh" : "assets/olden.efh";
    Terrain field;
    field.load({&path, 1}, 1);
    auto selected = std::find_if(std::begin(views), std::end(views),
                                 [&](View v) { return std::strcmp(v.name, argv[2]) == 0; });
    if (selected == std::end(views)) {
        throw std::runtime_error("unknown view");
    }
    View v = *selected;
    Scene scene;
    scene.camera = {v.eye, orientation(rad(v.heading), rad(v.pitch), rad(v.roll)), rad(v.fov)};
    scene.light = {orientation(rad(v.sunHeading), rad(v.sunHeight)).forward, 12};
    scene.weather.cover = 0.;
    scene.sensor.automatic = true;
    scene.wind.speed = argc > 3 ? std::stod(argv[3]) : 4.8;
    int count = argc > 4 ? std::stoi(argv[4]) : 0;
    double base = argc > 5 ? std::stod(argv[5]) : 7.134;
    unsigned scale = argc > 6 ? unsigned(std::stoul(argv[6])) : (count ? 3u : 2u);
    if (!(scale > 0 && scale <= 4 && count >= 0 && count <= 600 && scene.wind.speed >= 0 &&
          scene.wind.speed <= 15.)) {
        throw std::runtime_error("out of range");
    }
    VkExtent2D extent{640 * scale, 360 * scale};
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, extent);
    Frames queue;
    queue.create(gpu, true);
    auto forward = scene.camera.axes.forward;
    V3 velocity = unit({forward.x, forward.y, 0}) * 150.;
    int warmup = count ? 48 : 6;
    std::vector<Times> timings(count);
    std::vector<double> cpu(count);
    for (int i = -warmup; i < std::max(1, count); i++) {
        auto &frame = queue.slots[(i + warmup) % framesInFlight];
        frame.wait();
        if (i >= int(framesInFlight)) {
            timings[i - framesInFlight] = frame.report;
        }
        double t = i / 120.;
        scene.time = base + t;
        scene.camera.eye = v.eye + velocity * t;
        auto start = std::chrono::steady_clock::now();
        auto cmd = frame.begin();
        renderer.record(cmd, frame.index, field, scene, &frame);
        frame.submit();
        if (i >= 0 && count) {
            cpu[i] =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                    .count();
        }
    }
    queue.drain();
    for (int i = std::max(0, count - int(framesInFlight)); i < count; i++) {
        timings[i] = queue.slots[(i + warmup) % framesInFlight].report;
    }
    std::printf("%s U %.3f %ux%u %d observations p50/p95/p99 ms", v.name, scene.wind.speed,
                extent.width, extent.height, count);
    report("CPU", cpu);
    for (auto k : {"GPU", "waves", "mirror", "depth", "land"}) {
        std::vector<double> times;
        for (auto &t : timings) {
            if (!std::strcmp(k, "GPU")) {
                times.push_back(t.total);
            } else {
                for (unsigned j = 0; j < t.count; j++) {
                    if (!std::strcmp(t.names[j], k)) {
                        times.push_back(t.ms[j]);
                    }
                }
            }
        }
        report(k, times);
    }
    std::puts("");
    Buffer copy;
    copy.create(gpu, 4ull * extent.width * extent.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto cmd = gpu.begin();
    renderer.final.readback(cmd, copy);
    gpu.finish(cmd);
    std::filesystem::create_directories(argv[1]);
    std::string file = std::string(argv[1]) + "/" + v.name + "-" +
                       std::to_string(int(scene.wind.speed * 10 + .5)) + ".png";
    savePng(file.c_str(), extent, copy);
    return 0;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
