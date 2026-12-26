// Cost of jumping between the two fjord starts or through the resident atlas.
// No display, screenshot encoding, loading, or event handling in this timing.
#include "trial.hpp"
#include "contact.hpp"
#include "mount.hpp"
#include "renderer.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>

using namespace fly;
using namespace fly::itinerary;

namespace {
void summarize(const char *label, std::vector<double> &ms) {
    std::sort(ms.begin(), ms.end());
    auto q = [&](size_t p) { return ms[(ms.size() * p - 1) / 100]; };
    std::printf("  %-10s %.3f / %.3f / %.3f ms\n", label, q(50), q(95), q(99));
}
} // namespace

int main(int argc, char **argv) try {
    bool atlas = argc == 2 && std::string_view(argv[1]) == "--atlas";
    if (argc != 1 && !atlas) {
        throw std::invalid_argument("Try --atlas");
    }
    Terrain field;
    if (atlas) {
        loadGameAtlas(field);
    } else {
        field.loadFjord();
    }
    constexpr VkExtent2D size{1280, 720};
    Gpu gpu;
    gpu.open();
    if (!gpu.timerBits) {
        throw std::runtime_error("GPU timestamps are unavailable");
    }
    Renderer renderer;
    renderer.create(gpu, field, size);
    Frames queue;
    queue.create(gpu, true);
    std::vector<Scene> views;
    for (const auto &r : routes) {
        if (!atlas && r.region != Region::fjord) {
            continue;
        }
        Flight sim(field, r);
        Scene &scene = views.emplace_back();
        scene.sensor.automatic = true;
        scene.wind = sim.wind.breeze;
        scene.weather.wind = sim.wind.aloft();
        scene.weather.base = r.base;
        scene.weather.cover = r.cover;
        scene.light.sun = r.sun();
        scene.aircraft = airView(sim.a);
        scene.aircraft.clearance =
            sim.a.location.z - contactHeight(field, sim.a.location, {&renderer.contactLakes});
        scene.camera =
            mount(Mount::fin).camera(scene.aircraft, actionFov(double(size.width) / size.height));
    }
    if (views.size() < 2) {
        throw std::runtime_error("Need two or more starts");
    }
    auto extent = renderer.shadow.field.extent;
    std::printf("%zu starts · %u × %u shadow grid\n", views.size(), extent.width, extent.height);
    const auto &reference = views[atlas ? 1 : 0]; // Geiranger bend, 18% cover
    // Keep the same cut sequence. Change the sun, then restore each
    // region's own cloud cover and base.
    for (auto mode : {0, 1, 2}) {
        using Clock = std::chrono::steady_clock;
        constexpr unsigned warm = 12, count = 120;
        unsigned terrainUpdates{}, skyUpdates{};
        std::vector<double> total, shadow, cloud, cpu;
        for (auto v : {&total, &shadow, &cloud, &cpu}) {
            v->reserve(count);
        }
        auto collect = [&](const Times &t) {
            double land = 0, sky = 0;
            for (unsigned k = 0; k < t.count; ++k) {
                std::string_view name = t.names[k];
                if (name == "shadow") {
                    land += t.ms[k];
                    ++terrainUpdates;
                }
                if (name == "cloudlight") {
                    sky += t.ms[k];
                    ++skyUpdates;
                }
            }
            total.push_back(t.total);
            shadow.push_back(land);
            cloud.push_back(sky);
        };
        for (unsigned i = 0; i < warm + count; ++i) {
            auto &frame = queue.slots[i % framesInFlight];
            frame.wait();
            if (i >= warm + framesInFlight) {
                collect(frame.report);
            }
            Scene s = views[i % views.size()];
            if (mode < 2) {
                s.weather = reference.weather;
            }
            if (mode == 0) {
                s.light = reference.light;
            }
            s.time = double(i) / 120.;
            auto start = Clock::now();
            auto cmd = frame.begin();
            renderer.optics.reset();
            renderer.record(cmd, frame.index, field, s, &frame);
            auto end = Clock::now();
            if (i >= warm) {
                cpu.push_back(std::chrono::duration<double, std::milli>(end - start).count());
            }
            frame.submit();
        }
        queue.drain();
        for (const auto &frame : queue.slots) {
            collect(frame.report);
        }
        if (total.size() != count || cpu.size() != count) {
            throw std::runtime_error("Frame count mismatch");
        }
        std::printf("%s · %zu jumps · p50 / p95 / p99\n",
                    mode == 0   ? "Same sky"
                    : mode == 1 ? "Sun only"
                                : "Sun + cover",
                    total.size());
        summarize("CPU record", cpu);
        summarize("GPU total", total);
        summarize("shadow", shadow);
        summarize("cloudlight", cloud);
        std::printf("  %u shadow and %u cloudlight updates\n", terrainUpdates, skyUpdates);
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
