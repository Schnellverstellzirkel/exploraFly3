#include "renderer.hpp"
#include "eyewear.hpp"
#include "scene.hpp"
#include "edge.hpp"
#include <memory>
#include <string>
#include "flight.hpp"
#include "png.hpp"
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <stdexcept>
#include <string_view>
using namespace fly;

namespace {
Frame *active;
uint32_t firstCabin, cabinSize;
bool drawCabin, inCabin;
VkPipeline production, selected;
} // namespace

extern "C" VKAPI_ATTR void VKAPI_CALL __real_vkCmdBindPipeline(VkCommandBuffer, VkPipelineBindPoint,
                                                               VkPipeline);

extern "C" VKAPI_ATTR void VKAPI_CALL __wrap_vkCmdBindPipeline(VkCommandBuffer cmd,
                                                               VkPipelineBindPoint where,
                                                               VkPipeline pipeline) {
    if (active && cmd == active->cmd && where == VK_PIPELINE_BIND_POINT_GRAPHICS) {
        inCabin = pipeline == production;
        if (inCabin && selected) {
            pipeline = selected;
        }
    }
    __real_vkCmdBindPipeline(cmd, where, pipeline);
}

// Bracket exactly the one real opaque interior dispatch. No shader edits,
// profiling branches or clock probes belong in production.
extern "C" VKAPI_ATTR void VKAPI_CALL __real_vkCmdDrawIndexed(VkCommandBuffer, uint32_t, uint32_t,
                                                              uint32_t, int32_t, uint32_t);

extern "C" VKAPI_ATTR void VKAPI_CALL __wrap_vkCmdDrawIndexed(VkCommandBuffer cmd, uint32_t count,
                                                              uint32_t instances, uint32_t start,
                                                              int32_t offset, uint32_t instance) {
    if (active && cmd == active->cmd && count == cabinSize && start == firstCabin && inCabin) {
        active->mark("pre");
        if (drawCabin) {
            __real_vkCmdDrawIndexed(cmd, count, instances, start, offset, instance);
        }
        active->mark("panel");
    } else {
        __real_vkCmdDrawIndexed(cmd, count, instances, start, offset, instance);
    }
}

namespace {
struct Meter {
    std::vector<double> samples;

    void print(const char *label) {
        std::sort(samples.begin(), samples.end());
        auto q = [&](size_t centile) { return samples.at((samples.size() - 1) * centile / 100); };
        printf(",%s,%zu,%.3f,%.3f,%.3f", label, samples.size(), q(50), q(95), q(99));
    }
};

struct Report {
    Meter pre, panel, after, sum, total, record;

    void add(const Times &t) {
        double combined = 0;
        for (uint32_t i = 0; i < t.count; ++i) {
            auto name = std::string_view(t.names[i]);
            double us = 1000 * t.ms[i];
            if (name == "pre") {
                pre.samples.push_back(us);
            } else if (name == "panel") {
                panel.samples.push_back(us);
            } else if (name == "Wyvern") {
                after.samples.push_back(us);
            } else {
                continue;
            }
            combined += us;
        }
        sum.samples.push_back(combined);
        total.samples.push_back(1000 * t.total);
    }

    void print(const char *view, const char *label) {
        printf("%s,%s", view, label);
        pre.print("hull");
        panel.print("cabin");
        after.print("glass");
        sum.print("aircraft");
        total.print("total");
        record.print("cpu");
        printf("\n");
    }
};

struct CameraView {
    std::string_view name;
    VkExtent2D extent;
    V3 origin;
    double heading, elevation, fov;
    bool inside = true;
};

constexpr CameraView views[]{
    {"fpv", {1920, 1080}, wyvern::eye + eyewear::corner, 0, -6.5, 41.56},
    {"glasses", {1280, 720}, wyvern::eye + eyewear::corner, 0, -6.5, 41.56},
    {"instruments", {1280, 720}, wyvern::eye + eyewear::corner, 6, -31, 36},
    {"tub", {1280, 720}, wyvern::eye + eyewear::corner, 3, -49, 48},
    {"forward", {1920, 1080}, wyvern::eye, 0, -6.5, 65},
    {"gauges", {1920, 1080}, wyvern::eye, 0, -31, 32},
    {"port", {1440, 1080}, wyvern::eye, -36, -35, 42},
    {"starboard", {1440, 1080}, wyvern::eye, 36, -35, 42},
    {"dial", {1024, 1024}, wyvern::eye, -6.5, -25, 10},
    {"altimeter", {1024, 1024}, wyvern::eye, -7.8, -33, 9},
    {"engine", {1024, 1024}, wyvern::eye, 17, -29, 16},
    {"foldback", {1280, 720}, wyvern::eye, -95, -32, 58},
    {"manual", {980, 836}, {0, -.669, 1.455}, 0, -20.4, 36},
    {"fin", {1920, 1080}, wyvern::finCamera, 0, -12, 60.44, false},
    {"chase", {1920, 1080}, {-7.5, -15.1, 3.8}, 26, -10, 45, false},
};

struct Trial {
    std::string label;
    std::unique_ptr<Pass> custom;
    Report timings;

    explicit Trial(std::string id) : label(std::move(id)) {}

    void create(const Gpu &gpu, const Renderer &r) {
        auto &a = r.aircraft;
        custom = std::make_unique<Pass>();
        Binding mesh = storage(a.geometry);
        mesh.buffer.range = a.indexOffset;
        auto file = "cockpit-" + label + ".frag";
        auto vert = (label.starts_with("stage") || label == "vcloud")
                        ? "cockpit-" + label + ".vert"
                        : (label == "legacy" ? "wyvern.vert" : "panel.vert");
        custom->graphics(
            gpu, vert.c_str(), file.c_str(), Raster{VK_FORMAT_R16G16B16A16_SFLOAT},
            {uniform(r.uniforms, sceneStride), mesh, texture(r.sky.view, gpu.linear),
             texture(r.shadow.field, gpu.repeat), texture(a.map, gpu.nearest),
             slot(5, texture(r.clouds.shade, gpu.repeat)),
             slot(6, texture(a.lettering, gpu.linear)), slot(7, texture(r.paint, gpu.repeat)),
             slot(8, texture(r.panorama, gpu.linear)), slot(9, texture(a.stencils, gpu.linear)),
             slot(10, texture(a.hides, gpu.repeat)), slot(11, texture(a.scales, gpu.linear)),
             slot(12, uniform(a.rearCamera, a.rearStride)),
             slot(13, texture(a.rearImage, gpu.linear)),
             slot(14, texture(a.cockpitMap, gpu.nearest))},
            a.panel.pushSize);
    }
};

void compare(const Gpu &gpu, Renderer &renderer, const Terrain &field, Scene scene,
             std::vector<Trial> &records) {
    scene.temporal = scene.sensor.automatic = false;
    const auto dims = renderer.final.extent;
    size_t bytes = 4ull * dims.width * dims.height;
    Buffer copy;
    copy.create(gpu, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto capture = [&](Trial &trial) {
        auto cmd = gpu.begin();
        if (trial.custom) {
            std::swap(trial.custom->pipeline, renderer.aircraft.panel.pipeline);
        }
        renderer.record(cmd, 0, field, scene);
        if (trial.custom) {
            std::swap(trial.custom->pipeline, renderer.aircraft.panel.pipeline);
        }
        renderer.final.readback(cmd, copy);
        gpu.finish(cmd);
        return static_cast<const uint8_t *>(copy.ptr);
    };
    auto p = capture(records[1]);
    std::vector<uint8_t> base(p, p + bytes);
    puts("delta,kernel,elements,nonzero,rms,max,overTwo");
    for (size_t i = 1; i < records.size(); ++i) {
        auto after = capture(records[i]);
        int largest = 0, changed = 0, large = 0;
        double sq = 0.;
        for (size_t k = 0; k < bytes; ++k) {
            if ((k & 3u) != 3u) {
                int d = std::abs(int(after[k]) - int(base[k]));
                changed += d > 0;
                large += d > 2;
                sq += d * d;
                largest = std::max(largest, d);
            }
        }
        printf("delta,%s,%zu,%d,%.8f,%d,%d\n", records[i].label.c_str(), bytes / 4 * 3, changed,
               std::sqrt(sq / (bytes / 4 * 3)), largest, large);
    }
}

void measureView(const Gpu &gpu, Renderer &renderer, const Terrain &field, Scene scene, int frames,
                 const char *name) {
    Frames queue;
    queue.create(gpu, true);
    firstCabin = renderer.aircraft.pilotEnd;
    cabinSize = renderer.aircraft.opaqueEnd - firstCabin;
    printf("Cabin %u indices at %u, frame units microseconds, n/median/p95/p99\n", cabinSize,
           firstCabin);
    production = renderer.aircraft.panel.pipeline;
    std::vector<Trial> records;
    records.emplace_back("omitted");
    records.emplace_back("production");
    if (const char *list = std::getenv("CABIN_PROFILES")) {
        std::string_view rest(list);
        while (!rest.empty()) {
            auto pos = rest.find(',');
            auto &trial = records.emplace_back(std::string(rest.substr(0, pos)));
            trial.create(gpu, renderer);
            if (pos == std::string_view::npos) {
                break;
            }
            rest.remove_prefix(pos + 1);
        }
    }
    if (std::getenv("CABIN_DELTA")) {
        compare(gpu, renderer, field, scene, records);
    }
    if (std::getenv("CABIN_EDGES")) {
        for (auto site : cabin_test::edges(renderer, field, gpu, scene)) {
            if (site.score == 0.) {
                continue;
            }
            Scene low = scene;
            V3 move =
                site.target - (scene.aircraft.centre + scene.aircraft.axes.world({0., .553, 1.08}));
            low.aircraft.centre += move;
            low.aircraft.altitude = low.aircraft.centre.z;
            low.camera.eye += move;
            printf("edge,%s,%.4f,%.4f,%.4f,radius,%.4f,clearance,%.3f\n", site.name, site.target.x,
                   site.target.y, site.target.z, site.radius, site.clearance);
            compare(gpu, renderer, field, low, records);
        }
    }
    int count = int(records.size());
    int warm = std::max(40, 8 * count);
    warm = (warm + 2 * count - 1) / (2 * count) * (2 * count);
    auto state = [&](int i) { return (i / count) & 1 ? count - 1 - i % count : i % count; };
    for (int i = 0; i < warm + count * frames + int(framesInFlight); ++i) {
        auto &slot = queue.slots[i % framesInFlight];
        slot.wait();
        int received = i - int(framesInFlight);
        if (received >= warm) {
            records[state(received)].timings.add(slot.report);
        }
        if (i >= warm + count * frames) {
            continue;
        }
        scene.time = i / 240.;
        double angle = std::fmod(scene.time * scene.aircraft.rpm * pi / 30., 2 * pi);
        scene.aircraft.frontAngle = angle;
        scene.aircraft.rearAngle = wyvern::rearOffset - angle;
        auto cmd = slot.begin();
        active = &slot;
        inCabin = false;
        auto &record = records[state(i)];
        selected = record.custom ? record.custom->pipeline : VK_NULL_HANDLE;
        drawCabin = state(i) != 0;
        auto start = std::chrono::steady_clock::now();
        renderer.record(cmd, slot.index, field, scene, &slot);
        auto end = std::chrono::steady_clock::now();
        active = nullptr;
        if (i >= warm) {
            record.timings.record.samples.push_back(
                std::chrono::duration<double, std::micro>(end - start).count());
        }
        slot.submit();
    }
    queue.drain();
    for (auto &trial : records) {
        trial.timings.print(name, trial.label.c_str());
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 3) {
        throw std::runtime_error("Usage cockpit-profile FILE VIEW [pairs [bank sunBearing sunPitch "
                                 "climb speed altitude autoFrames clearance]]");
    }
    auto value = [&](int i, double fallback) { return argc > i ? std::atof(argv[i]) : fallback; };
    auto view = std::find_if(std::begin(views), std::end(views),
                             [&](auto &v) { return v.name == argv[2]; });
    if (view == std::end(views)) {
        throw std::runtime_error("Unknown view");
    }
    int pairs = int(value(3, 0));
    if (pairs < 0 || pairs > 1000) {
        throw std::runtime_error("Pair count must be 0..1000");
    }
    auto frame = launch({-4400, 9230, value(9, 2000)}, rad(116), rad(value(7, -3)),
                        rad(value(4, 26)), value(8, 137));
    Scene scene;
    scene.aircraft = airView(frame, view->inside);
    scene.light.sun = orientation(rad(value(5, 25)), rad(value(6, 37))).forward;
    scene.camera.eye = frame.location + frame.pose * view->origin;
    scene.camera.axes = (frame.pose * attitude(rad(view->heading), rad(view->elevation))).axes();
    scene.camera.nearPlane = .035;
    scene.camera.verticalFov = rad(view->fov);
    if (view->name == "fpv" || view->name == "glasses" || view->name == "instruments" ||
        view->name == "tub") {
        scene.camera = eyewear::view(scene.aircraft,
                                     (view->name == "glasses" || view->name == "fpv")
                                         ? eyewear::field(16. / 9.)
                                         : rad(view->fov),
                                     rad(view->heading), rad(view->elevation + 6.5));
    }
    if (auto pose = std::getenv("CABIN_VIEW")) {
        double yaw, pitch, vfov;
        if (std::sscanf(pose, "%lf,%lf,%lf", &yaw, &pitch, &vfov) != 3) {
            throw std::runtime_error("CABIN_VIEW expects yaw,pitch,verticalFOV in degrees");
        }
        scene.camera = eyewear::view(scene.aircraft, rad(vfov), rad(yaw), rad(pitch + 6.5));
    }
    if (auto target = std::getenv("CABIN_AIM")) {
        V3 point;
        double vfov;
        if (std::sscanf(target, "%lf,%lf,%lf,%lf", &point.x, &point.y, &point.z, &vfov) != 4) {
            throw std::runtime_error(
                "CABIN_AIM expects x,y,z in body metres then verticalFOV in degrees");
        }
        for (int i = 0; i < 20; ++i) {
            V3 ray = point - scene.aircraft.axes.local(scene.camera.eye - scene.aircraft.centre);
            double yaw = std::atan2(ray.x, ray.y),
                   pitch = std::atan2(ray.z, std::hypot(ray.x, ray.y));
            scene.camera = eyewear::view(scene.aircraft, rad(vfov), yaw, pitch + rad(6.5));
        }
    }
    if (argc > 11) {
        scene.aircraft.clearance = value(11, -1.);
    }
    if (std::getenv("CABIN_CLEAR")) {
        scene.weather.cover = 0.;
    }
    scene.density = 195;
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    renderer.create(gpu, field, view->extent);
    Buffer copy;
    copy.create(gpu, 4ull * view->extent.width * view->extent.height,
                VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    int autoFrames = std::clamp(int(value(10, 0)), 0, 1800);
    if (autoFrames) {
        scene.sensor.automatic = true;
        // Let the same light meter and temporal history as the live view
        // settle at a fixed camera pose. No alternation during warmup.
        for (int i = 0; i < autoFrames; ++i) {
            scene.time = i / 60.;
            auto warm = gpu.begin();
            renderer.record(warm, i % framesInFlight, field, scene);
            gpu.finish(warm);
        }
        scene.time = autoFrames / 60.;
    }
    auto cmd = gpu.begin();
    renderer.record(cmd, autoFrames % framesInFlight, field, scene);
    renderer.final.readback(cmd, copy);
    gpu.finish(cmd);
    savePng(argv[1], view->extent, copy);
    auto source = renderer.sky.frame(scene.camera, double(view->extent.width) / view->extent.height,
                                     scene.light);
    constexpr V3 photopic{.2126, .7152, .0722};
    double lux = dot(source.ambient.xyz() * pi + source.direct.xyz() * std::max(0.f, source.sun.z),
                     photopic) *
                 (133100. / dot(photopic, {1, .982, .965}));
    printf("Incident %.6f lux at sun elevation %.2f\n", lux, value(6, 37));
    auto exp = renderer.optics.exposure;
    printf("Exposure gain %.4f, shutter %.3f ms, ISO %.2f\n", exp.gain, exp.shutter * 1000.,
           exp.iso);
    printf("%s, terrain derived from Kartverket CC BY 4.0\n", argv[1]);
    if (pairs) {
        measureView(gpu, renderer, field, scene, pairs, argv[2]);
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
