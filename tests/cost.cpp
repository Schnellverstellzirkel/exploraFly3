#include "renderer.hpp"
#include "stage_times.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string_view>
using namespace fly;
using Clock = std::chrono::steady_clock;

double ms(Clock::time_point t) {
    return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
}

int main(int argc, char **argv) try {
    auto start = Clock::now();
    uint32_t w = argc > 1 ? unsigned(atoi(argv[1])) : 1920;
    int n = argc > 2 ? atoi(argv[2]) : 600;
    int warm = argc > 3 ? atoi(argv[3]) : 120;
    bool trace = argc <= 4 || atoi(argv[4]) != 0;
    if (w < 64 || w > 8192 || n < 1 || n > 250000 || warm < 1 || warm > 10000) {
        throw std::runtime_error("Bad benchmark dimensions");
    }
    VkExtent2D size{w, w * 9 / 16};
    Gpu gpu;
    gpu.open();
    Terrain field;
    const bool road = argc > 6 && std::string_view(argv[6]) == "road";
    if (road) {
        const char *path = "assets/olden.efh";
        field.load({&path, 1}, 1);
    } else {
        field.loadFjord();
    }
    Renderer renderer;
    renderer.create(gpu, field, size);
    Frames queue;
    queue.create(gpu, trace);
    double setup = ms(start);
    std::vector<Times> readings(n);
    std::vector<double> cpu(n);
    Scene scene;
    scene.light.sun = orientation(rad(135), rad(13)).forward;
    if (argc > 5) {
        scene.density = atof(argv[5]);
    }
    auto render = [&](int i, Frame &frame) {
        double t = i > 0 ? double(i) / n : 0.;
        auto cmd = frame.begin();
        scene.time = t * 16.;
        scene.camera.eye = {-4650. + 3700. * t, 9420. - 2430. * t, 730. + 425. * std::sin(pi * t)};
        scene.camera.axes = orientation(rad(118. - 48. * t), rad(-12. + 5. * std::sin(2 * pi * t)),
                                        rad(-13. * std::sin(4 * pi * t)));
        if (road) {
            scene.camera.eye = {4028.6 - 10. * t, 1040. + 63. * t, 6.4};
            scene.camera.axes = orientation(rad(-9.), rad(-7.), rad(0.));
            scene.camera.verticalFov = rad(50.);
            scene.light.sun = orientation(rad(212.), rad(43.)).forward;
        }
        renderer.record(cmd, frame.index, field, scene, &frame);
        frame.submit();
    };
    for (int i = 0; i < warm; i++) {
        auto &f = queue.slots[i % framesInFlight];
        f.wait();
        render(0, f);
        if (!i) {
            f.wait();
            if (f.report.count) {
                printf("setup %.2f ms · first frame GPU %.3f ms · first pass %.3f ms\n", setup,
                       f.report.total, f.report.ms[0]);
            } else {
                printf("setup %.2f ms · GPU timestamps %s\n", setup,
                       trace ? "unavailable" : "disabled");
            }
        }
    }
    queue.drain();
    start = Clock::now();
    int inflight = int(framesInFlight);
    for (int i = 0; i < n; ++i) {
        auto &f = queue.slots[i % inflight];
        f.wait();
        if (i >= inflight) {
            readings[i - inflight] = f.report;
        }
        auto work = Clock::now();
        render(i, f);
        cpu[i] = ms(work);
    }
    queue.drain();
    double duration = ms(start);
    for (int i = std::max(0, n - inflight); i < n; ++i) {
        readings[i] = queue.slots[i % inflight].report;
    }
    auto summarize = [&](const char *name, auto get) {
        std::vector<double> values(n);
        double total = 0;
        for (int i = 0; i < n; i++) {
            values[i] = get(i);
            total += values[i];
        }
        std::sort(values.begin(), values.end());
        auto q = [&](double p) { return values[int(p * (n - 1))]; };
        printf("%9s  %8.4f %8.4f %8.4f %8.4f %8.4f\n", name, total / n, q(.5), q(.95), q(.99),
               values.back());
    };
    printf("headless %ux%u · %d frames after %d warmup · %.1f FPS · wall %.4f ms/frame\n",
           size.width, size.height, n, warm, n * 1000. / duration, duration / n);
    printf("       ms      mean      p50      p95      p99      max\n");
    summarize("CPU work", [&](int i) { return cpu[i]; });
    if (trace && gpu.timerBits) {
        auto stages = benchmark::stageNames(readings);
        summarize("GPU", [&](int i) { return readings[i].total; });
        for (auto name : stages) {
            summarize(name.data(), [&](int i) { return benchmark::stageMs(readings[i], name); });
        }
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
