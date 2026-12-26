#include "views.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
using namespace fly;

int main(int argc, char **argv) try {
    int count = argc > 1 ? std::atoi(argv[1]) : 300;
    if (count < 10 || count > 10000) {
        return 1;
    }
    VkExtent2D size{1920, 1080};
    Gpu gpu;
    gpu.open();
    const char *path = "assets/olden.efh";
    Terrain field;
    field.load({&path, 1}, 1);
    Renderer renderer;
    renderer.create(gpu, field, size);
    Frames queue;
    queue.create(gpu, true);
    std::printf("1920x1080, times in ms, p50/p95/p99, 120 warm-up frames per pose\n");
    auto run = [&](const char *name, Scene scene, V3 velocity = {}) {
        std::vector<Times> times(count);
        std::vector<double> cpu(count);
        auto origin = scene.camera.eye;
        int warmup = 120;
        for (int it = -warmup; it < count; ++it) {
            auto &frame = queue.slots[(it + warmup) % framesInFlight];
            frame.wait();
            if (it >= int(framesInFlight)) {
                times[it - framesInFlight] = frame.report;
            }
            scene.time = it > 0 ? it * (1. / 240.) : 0.;
            scene.camera.eye = origin + velocity * scene.time;
            auto t = std::chrono::steady_clock::now();
            auto cmd = frame.begin();
            renderer.record(cmd, frame.index, field, scene, &frame);
            frame.submit();
            if (it >= 0) {
                cpu[it] =
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t)
                        .count();
            }
        }
        queue.drain();
        for (int it = count - int(framesInFlight); it < count; ++it) {
            times[it] = queue.slots[(it + warmup) % framesInFlight].report;
        }
        std::printf("%s %d", name, count);
        auto report = [&](const char *label, std::vector<double> &samples) {
            std::sort(samples.begin(), samples.end());
            std::printf("  %s %.4f/%.4f/%.4f", label, samples[count / 2], samples[count * 95 / 100],
                        samples[count * 99 / 100]);
        };
        report("cpu", cpu);
        auto quantiles = [&](const char *label, auto fn) {
            std::vector<double> samples(count);
            for (int i = 0; i < count; ++i) {
                samples[i] = fn(times[i]);
            }
            report(label, samples);
        };
        quantiles("gpu", [](const Times &t) { return t.total; });
        for (auto k : {"waves", "land", "mirror"}) {
            quantiles(k, [&](const Times &t) {
                for (unsigned j = 0; j < t.count; ++j) {
                    if (!std::strcmp(t.names[j], k)) {
                        return t.ms[j];
                    }
                }
                return 0.;
            });
        }
        std::puts("");
    };
    Scene scene = reference("olden").scene;
    scene.density = 168;
    run("registered", scene);
    scene.camera = {{4550., 2500., 42.}, orientation(rad(0), rad(-44)), rad(54)};
    run("calm", scene);
    scene.camera = {{4420., 2630., 24.}, orientation(rad(-74), rad(-8), rad(29)), rad(54)};
    run("shore", scene);
    scene.camera = {{4500., 2820., 32.}, orientation(rad(192), rad(-7), rad(23)), rad(54)};
    run("flyby", scene, {0., -155., 0.});
    scene.camera = {{22300., 18000., 12.}, orientation(rad(93), rad(-44)), rad(54)};
    run("ocean", scene);
    scene.camera = {{22300., 18000., 500.}, orientation(rad(93), rad(-44)), rad(54)};
    run("offshore", scene);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
