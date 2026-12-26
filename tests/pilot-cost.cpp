#include "flight.hpp"
#include "eyewear.hpp"
#include "renderer.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string_view>

using namespace fly;

namespace {
struct View {
    const char *name;
    V3 origin;
    double azimuth, tilt, fov;
    bool cockpit, rig{};
};

constexpr View views[]{{"forward", wyvern::eye, 0, -6.5, 65, true},
                       {"down", wyvern::eye, 0, -53, 60, true},
                       {"tub", {}, 3, -49, 48, true, true},
                       {"jeans", {}, -13, -63, 21, true, true},
                       {"zoom", {}, -13, -63, 4, true, true},
                       {"sling", {}, 66, -63.5, 65, true, true},
                       {"fin", wyvern::finCamera, 0, -12, 60, false},
                       {"port", wyvern::portCamera, 90, 8, 60, false}};

struct Pair {
    double without, with;
};

struct Metrics {
    Pair shadow, material;
};

void report(const char *title, const std::vector<Metrics> &pairs, Pair Metrics::*field) {
    std::vector<double> a, b, d;
    for (auto &m : pairs) {
        auto t = m.*field;
        if (t.without <= 0. || t.with <= 0.) {
            throw std::runtime_error("Missing aircraft timestamps");
        }
        a.push_back(t.without);
        b.push_back(t.with);
        d.push_back(t.with - t.without);
    }
    auto stats = [](std::vector<double> &v) {
        std::sort(v.begin(), v.end());
        std::printf(" %.1f/%.1f/%.1f", 1.e3 * v[v.size() / 2], 1.e3 * v[(v.size() - 1) * 95 / 100],
                    1.e3 * v[(v.size() - 1) * 99 / 100]);
    };
    std::printf("%s µs p50/95/99 | pilot ranges skipped", title);
    stats(a);
    std::printf(" | retained");
    stats(b);
    std::printf(" | paired Δ");
    stats(d);
    std::puts("");
}

void compare(const Gpu &gpu, Renderer &renderer, const Terrain &field, const View &view,
             int pairs) {
    auto a = launch({-4400, 9230, 995}, rad(115), 0, rad(12));
    auto &plane = renderer.aircraft;
    const auto first = plane.endRotors;
    const auto last = view.cockpit ? plane.exteriorEnd : plane.pilotEnd;
    if (last <= first || a.rpm <= 0) {
        throw std::runtime_error("Invalid pilot draw range");
    }
    Scene scene;
    scene.light.sun = orientation(rad(28), rad(42)).forward;
    scene.temporal = false;
    scene.aircraft = airView(a, view.cockpit);
    scene.camera = {a.location + a.pose * view.origin,
                    (a.pose * attitude(rad(view.azimuth), rad(view.tilt))).axes(), rad(view.fov),
                    .035};
    if (view.rig) {
        scene.camera = eyewear::view(scene.aircraft, rad(view.fov), rad(view.azimuth),
                                     rad(view.tilt + 6.5));
    }
    Frames queue;
    queue.create(gpu, true);
    constexpr int warm = 24;
    std::vector<Metrics> timings(pairs);
    auto active = [](int i) { return (i ^ (i >> 1)) & 1; };
    auto collect = [&](int i, const Times &t) {
        if (i < warm) {
            return;
        }
        auto &m = timings[(i - warm) / 2];
        for (unsigned j = 0; j < t.count; j++) {
            std::string_view tag = t.names[j];
            if (tag != "hull shadow" && tag != "Wyvern") {
                continue;
            }
            Pair &p = tag == "Wyvern" ? m.material : m.shadow;
            (active(i) ? p.with : p.without) = t.ms[j];
        }
    };
    const int count = warm + 2 * pairs;
    for (int i = 0; i < count + int(framesInFlight); i++) {
        auto &slot = queue.slots[i % framesInFlight];
        slot.wait();
        collect(i - int(framesInFlight), slot.report);
        if (i >= count) {
            continue;
        }
        scene.time = double(i / 2) / 240;
        scene.aircraft.frontAngle = std::fmod(scene.time * a.rpm * pi / 30, 2 * pi);
        scene.aircraft.rearAngle = wyvern::rearOffset - scene.aircraft.frontAngle;
        scene.aircraft.controls.roll = .58 * std::sin(scene.time * 12.);
        scene.aircraft.controls.pitch = .42 * std::cos(scene.time * 8.);
        // At nonzero rpm the renderer skips the moving blades. Extend the
        // skipped interval to the end of the pilot for the control frame.
        // Cabin, canopy, light bake and all allocations are identical.
        plane.endRotors = active(i) ? first : last;
        auto cmd = slot.begin();
        renderer.record(cmd, slot.index, field, scene, &slot);
        slot.submit();
    }
    plane.endRotors = first;
    std::printf("%s · %d pairs · %u triangles in range\n", view.name, pairs, (last - first) / 3);
    report("cast", timings, &Metrics::shadow);
    report("draw", timings, &Metrics::material);
}
} // namespace

int main(int argc, char **argv) try {
    int pairs = argc > 1 ? std::atoi(argv[1]) : 100;
    if (pairs < 8 || pairs > 2000) {
        throw std::invalid_argument("8 to 2000 pairs required");
    }
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    renderer.create(gpu, field, {1920, 1080});
    for (auto &v : views) {
        if (argc > 2 && std::find(argv+2, argv+argc, std::string_view(v.name)) == argv+argc) {
            continue;
        }
        compare(gpu, renderer, field, v, pairs);
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
