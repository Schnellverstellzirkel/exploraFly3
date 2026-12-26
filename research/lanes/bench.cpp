#include "views.hpp"
#include "lanes.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace fly;
using Clock = std::chrono::steady_clock;

namespace {
double mark(const Times &r, std::string_view stage) {
    if (stage == "total") {
        return r.total;
    }
    for (unsigned i = 0; i < r.count; i++) {
        if (stage == r.names[i]) {
            return r.ms[i];
        }
    }
    throw std::runtime_error("Missing GPU stage");
}

double q(std::vector<double> v, double p) {
    size_t i = size_t((v.size() - 1) * p);
    std::nth_element(v.begin(), v.begin() + i, v.end());
    return v[i];
}

void summary(const char *label, const std::vector<double> &x) {
    double sum = 0.;
    for (double v : x) {
        sum += v;
    }
    std::printf("%-10s %.5f %.5f %.5f %.5f\n", label, sum / x.size(), q(x, .5), q(x, .95),
                q(x, .99));
}
} // namespace

int main(int argc, char **argv) try {
    int pairs = argc > 1 ? std::atoi(argv[1]) : 144;
    if (pairs < 10 || pairs > 1000) {
        return 2;
    }
    bool low = argc > 2 && std::string_view(argv[2]) == "low";
    bool vatn = argc > 2 && std::string_view(argv[2]) == "vatn";
    auto view = reference(vatn ? "vatn" : "olden");
    auto &scene = view.scene;
    scene.temporal = false;
    scene.density = 168;
    if (low) {
        scene.camera = {{5560., 4080., 92.}, orientation(rad(197), rad(-33), rad(-7)), rad(59)};
    }
    auto camera = scene.camera;
    VkExtent2D size = vatn ? VkExtent2D{1080, 1920} : VkExtent2D{1920, 1080};
    Terrain field;
    field.load({&view.map, 1}, 1);
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Frames queue;
    queue.create(gpu, true);
    constexpr int warm = 28;
    std::vector<Times> rows(2 * (pairs + warm));
    for (int i = 0; i < int(rows.size()); ++i) {
        auto &frame = queue.slots[i % framesInFlight];
        frame.wait();
        if (i >= int(framesInFlight)) {
            rows[i - framesInFlight] = frame.report;
        }
        const double t = double(std::max(0, i / 2 - warm)) / pairs;
        scene.camera = camera;
        scene.time = t;
        scene.camera.eye = scene.camera.eye + camera.axes.forward * ((low ? 55. : 120.) * t);
        renderer.noLanes = ((i % 2) ^ (i / 2 % 2)) == 0;
        auto cmd = frame.begin();
        renderer.record(cmd, frame.index, field, scene, &frame);
        frame.submit();
    }
    queue.drain();
    for (unsigned i = 0; i < framesInFlight; ++i) {
        rows[rows.size() - framesInFlight + i] = queue.slots[i].report;
    }
    std::printf(
        "GPU %s %ux%u, %s, %d adjacent AB/BA pairs after %d warmup pairs, %lu bytes table\n",
        gpu.properties.deviceName, size.width, size.height,
        low    ? "low"
        : vatn ? "vatn"
               : "olden",
        pairs, warm, static_cast<unsigned long>(renderer.laneTable.size));
    std::printf("ms         mean    p50      p95      p99\n");
    for (auto stage : {"land", "mirror", "total"}) {
        std::vector<double> a, b, delta;
        for (int i = warm; i < warm + pairs; i++) {
            double x = mark(rows[2 * i + i % 2], stage), y = mark(rows[2 * i + 1 - i % 2], stage);
            a.push_back(x);
            b.push_back(y);
            delta.push_back(y - x);
        }
        std::printf("%s\n", stage);
        summary("baseline", a);
        summary("lanes", b);
        summary("delta", delta);
    }
    std::vector<double> setup;
    auto path = std::getenv("LANES_ASSET");
    for (int i = 0; i < 12; ++i) {
        auto start = Clock::now();
        auto words = lanes::read(path ? path : "assets/lanes.efl");
        double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        if (i > 1) {
            setup.push_back(ms);
        }
    }
    summary("CPU read", setup);
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
