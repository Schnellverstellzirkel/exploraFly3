#include "renderer.hpp"
#include "png.hpp"
#include "cockpit.hpp"
#include "flight.hpp"
#include "eyewear.hpp"
#include "timeline.hpp"
#include <cstdio>
#include <stdexcept>
#include <string>

using namespace fly;

namespace {
void command() {
    for (bool opening : {true, false}) {
        Pilot p{.boost = opening ? 0. : 1., .cruise = false};
        auto a = launch({0, 0, 1200}, 0., 0., 0., 125., {}, p);
        if (std::abs(a.lever - a.power) > 1.e-9) {
            throw std::runtime_error("initial lever mismatch");
        }
        p.boost = 1. - p.boost;
        for (int tick = 0; tick < Timeline::hz / 5; ++tick) {
            integrate(a, p, {}, Timeline::step);
        }
        auto view = airView(a, true);
        std::printf("200 ms %s · lever %.4f, shaft %.4f, separation %.1f mm\n",
                    opening ? "opening" : "closing", view.lever, view.power,
                    154 * std::abs(view.lever - view.power));
        if (view.lever != a.lever || view.power != a.power ||
            (opening ? view.lever - view.power : view.power - view.lever) < .25) {
            throw std::runtime_error("lever lagged with shaft output");
        }
    }
}

struct Angle {
    const char *name;
    double yaw, pitch, fov;
    V3 input;
    double throttle;
    bool glasses = false;
};

constexpr Angle views[]{{"down", -9, -53, 49, {}, .5},
                        {"grip", 0, -53, 22, {}, .5},
                        {"pedals", 12, -55, 20, {0, 1, 1}, .5},
                        {"idle", -54, -55, 27, {}, 0},
                        {"power", -54, -55, 27, {}, 1},
                        {"push", 0, -51, 49, {-1, 1, 1}, 1},
                        {"pull", 0, -51, 49, {1, -1, -1}, 0},
                        {"forward", 0, -6.5, 65, {}, .5},
                        {"oblique", 8, -54, 0, {}, .5, true},
                        {"oblique-power", -47, -58, 0, {}, 1, true},
                        {"oblique-push", 10, -44, 0, {-1, .5, -1}, .5, true},
                        {"oblique-forward", 0, -6.5, 0, {}, .5, true}};

struct Slice {
    uint32_t first, count;
};

Slice locate() {
    // Locate the index interval once. Match the complete submesh so a
    // new assembly order cannot silently benchmark the wrong pieces.
    auto hull = wyvern::build();
    wyvern::Builder assembly;
    wyvern::controls(assembly);
    uint32_t n = assembly.indices.size();
    for (uint32_t j = hull.pilot; j + n <= hull.inside; j += 3) {
        auto base = hull.indices[j] - assembly.indices.front();
        if (base + assembly.vertices.size() > hull.vertices.size()) {
            continue;
        }
        if (norm2(hull.vertices[base].point.xyz() - assembly.vertices.front().point.xyz()) != 0.) {
            continue;
        }
        if (std::equal(assembly.indices.begin(), assembly.indices.end(), hull.indices.begin() + j,
                       [base](auto x, auto y) { return x + base == y; })) {
            return {j, n};
        }
    }
    throw std::runtime_error("control submesh absent or reordered");
}

void time(const Gpu &gpu, Renderer &renderer, Slice section, const Scene &scene, const char *name) {
    auto &a = scene.aircraft;
    auto &aircraft = renderer.aircraft;
    std::array<F4, 8> params{
        {pack(a.centre - scene.camera.eye, 1 + a.lever),
         pack(a.axes.right),
         pack(a.axes.forward),
         pack(a.axes.up),
         pack({a.controls.pitch, a.controls.roll, a.controls.yaw}),
         {float(a.frontAngle), float(a.rearAngle), float(a.rpm), float(a.power)},
         {float(a.speed), float(a.altitude), float(a.load), 0},
         {}}};
    if (sizeof(params) != aircraft.panel.pushSize) {
        throw std::runtime_error("aircraft push constants changed");
    }
    auto draw = [&](VkCommandBuffer cmd, uint32_t n, bool cast) {
        if (cast) {
            beginDrawing(cmd, nullptr, &aircraft.map, true);
        } else {
            beginDrawing(cmd, &renderer.hdr, &renderer.depth, true);
        }
        vkCmdBindIndexBuffer(cmd, aircraft.geometry.handle, aircraft.indexOffset,
                             VK_INDEX_TYPE_UINT32);
        params[7].w = cast ? 1.f : 0.f;
        (cast ? aircraft.caster : aircraft.panel).bind(cmd, 0, params.data());
        vkCmdDrawIndexed(cmd, n, 1, section.first, 0, 0);
        vkCmdEndRendering(cmd);
        if (cast) {
            aircraft.map.transition(cmd, sampled);
        }
    };
    Frame frame;
    frame.create(gpu, 0, true);
    if (!frame.queries) {
        throw std::runtime_error("GPU timestamps unavailable");
    }
    using Costs = std::array<double, 160>;
    // Two stages per draw. Keep the two draws paired and alternate
    // their ordering to expose pipeline, clear and transition costs.
    std::array<Costs, 3> empty{}, full{};
    for (int j = -40; j < int(full[0].size()); ++j) {
        auto cmd = frame.begin();
        bool flip = j & 1;
        frame.mark("prepare");
        for (int pass = 0; pass < 2; ++pass) {
            uint32_t n = pass != flip ? section.count : 0;
            draw(cmd, n, true);
            frame.mark("shadow");
            draw(cmd, n, false);
            frame.mark("colour");
        }
        frame.submit();
        frame.wait();
        if (j >= 0) {
            for (int pass = 0; pass < 2; ++pass) {
                auto &record = pass != flip ? full : empty;
                record[0][j] = frame.report.ms[1 + 2 * pass] * 1000.;
                record[1][j] = frame.report.ms[2 + 2 * pass] * 1000.;
                record[2][j] = record[0][j] + record[1][j];
            }
        }
    }
    const char *stage[]{"shadow", "colour", "combined"};
    for (int k = 0; k < 3; ++k) {
        auto &a0 = empty[k];
        auto &a1 = full[k];
        Costs delta{};
        for (size_t j = 0; j < a0.size(); ++j) {
            delta[j] = a1[j] - a0[j];
        }
        std::sort(a0.begin(), a0.end());
        std::sort(a1.begin(), a1.end());
        std::sort(delta.begin(), delta.end());
        std::printf("%s %s · %zu draws · p50/p95/p99 %.2f/%.2f/%.2f µs · empty p50 %.2f · paired "
                    "delta p50 %.2f µs\n",
                    name, stage[k], a1.size(), a1[80], a1[152], a1[158], a0[80], delta[80]);
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 2) {
        throw std::runtime_error("controls-native OUTPUT_PREFIX|--time|--command");
    }
    if (std::string_view(argv[1]) == "--command") {
        command();
        return 0;
    }
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    constexpr VkExtent2D extent{1280, 720};
    renderer.create(gpu, field, extent);
    Buffer copy;
    copy.create(gpu, 4ull * extent.width * extent.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    bool timing = std::string_view(argv[1]) == "--time";
    Slice section = locate();
    for (auto v : views) {
        if (timing && std::string_view(v.name) != "down" && std::string_view(v.name) != "idle" &&
            std::string_view(v.name) != "forward" && std::string_view(v.name) != "oblique") {
            continue;
        }
        Scene scene;
        scene.temporal = false;
        scene.light.sun = orientation(rad(110), rad(63)).forward;
        auto &a = scene.aircraft;
        a.visible = a.cockpit = true;
        a.centre = {-4400, 9230, 2000};
        a.axes = orientation(rad(116), rad(3), rad(16));
        a.controls = {v.input.x, v.input.y, v.input.z};
        a.rpm = 1200;
        a.frontAngle = rad(13);
        a.rearAngle = wyvern::rearOffset - a.frontAngle;
        a.lever = v.throttle;
        a.power = .5;
        a.altitude = 2000;
        a.speed = 129;
        a.load = 1.04;
        constexpr auto cockpit = mount(Mount::cockpit);
        auto tilt = rad(v.pitch) - cockpit.pitch;
        if (v.glasses) {
            scene.camera = eyewear::view(a, eyewear::field(double(extent.width) / extent.height),
                                         rad(v.yaw), tilt);
        } else {
            scene.camera = cockpit.camera(a, rad(v.fov), rad(v.yaw), tilt);
        }
        auto cmd = gpu.begin();
        renderer.record(cmd, 0, field, scene);
        if (!timing) {
            renderer.final.readback(cmd, copy);
        }
        gpu.finish(cmd);
        if (timing) {
            time(gpu, renderer, section, scene, v.name);
        } else {
            savePng((std::string(argv[1]) + v.name + ".png").c_str(), extent, copy);
        }
    }
    std::printf("Cockpit controls · 1280 × 720 · terrain adapted from © Kartverket CC BY 4.0\n");
} catch (const std::exception &error) {

    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
