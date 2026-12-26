// Replay the same deterministic propeller motion from external and on-board
// viewpoints. Use this file in both binaries and omit the fittings in one.
#include "flight.hpp"
#include "renderer.hpp"
#include <array>
#include <cstdio>
#include <stdexcept>
#include <string_view>

using namespace fly;

namespace {
constexpr int frames = 160, warm = 40;

struct Samples {
    std::array<double, frames> data{};
    size_t count = 0;

    void append(double x) { data.at(count++) = 1e3 * x; }

    void report(std::string_view view, const char *stage) {
        if (count != frames) {
            throw std::runtime_error("Missing aircraft timestamps");
        }
        std::sort(data.begin(), data.end());
        std::printf("%-10s %-13s %7.2f %7.2f %7.2f µs\n", view.data(), stage, data[frames / 2],
                    data[(frames - 1) * 95 / 100], data[(frames - 1) * 99 / 100]);
    }
};

void test(Frames &queue, Renderer &renderer, const Terrain &field, std::string_view view) {
    Point origin{-4400, 9230, 950};
    auto frame = launch(origin, rad(116), 0.);
    frame.pose = attitude(rad(116), 0.);
    Scene s;
    s.aircraft = airView(frame, false);
    s.camera = cockpitCamera(frame, view == "chase" ? rad(45) : actionFov(16. / 9));
    if (view == "fin") {
        s.camera.axes = (frame.pose * attitude(0, rad(-12))).axes();
        s.camera.eye = origin + frame.pose * wyvern::finCamera;
    } else {
        s.camera.axes = (frame.pose * attitude(rad(-27), rad(-9))).axes();
        s.camera.eye = origin + frame.pose * V3{0, -.30, .72} - s.camera.axes.forward * 17.;
    }
    s.light.sun = orientation(rad(25), rad(37)).forward;
    s.density = 195;
    Samples hull, shadow;
    auto collect = [&](const Times &t) {
        for (uint32_t j = 0; j < t.count; ++j) {
            auto tag = std::string_view(t.names[j]);
            if (tag == "Wyvern") {
                hull.append(t.ms[j]);
            }
            if (tag == "hull shadow") {
                shadow.append(t.ms[j]);
            }
        }
    };
    for (int i = 0; i < frames + warm; ++i) {
        auto &slot = queue.slots[i % framesInFlight];
        slot.wait();
        if (i >= warm + int(framesInFlight)) {
            collect(slot.report);
        }
        s.time = i / 240.;
        double angle = std::fmod(s.time * s.aircraft.rpm * pi / 30., 2 * pi);
        s.aircraft.frontAngle = angle;
        s.aircraft.rearAngle = wyvern::rearOffset - angle;
        renderer.record(slot.begin(), slot.index, field, s, &slot);
        slot.submit();
    }
    queue.drain();
    for (auto &slot : queue.slots) {
        collect(slot.report);
    }
    shadow.report(view, "hull shadow");
    hull.report(view, "Wyvern");
}
} // namespace

int main() try {
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    renderer.create(gpu, field, {1920, 1080});
    Frames queue;
    queue.create(gpu, true);
    std::printf("1920x1080, %d timed frames, median / p95 / p99\n", frames);
    test(queue, renderer, field, "chase");
    test(queue, renderer, field, "fin");
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
