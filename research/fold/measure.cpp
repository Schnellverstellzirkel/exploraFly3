#include "flight.hpp"
#include "foil.hpp"
#include "fold.hpp"
#include "png.hpp"
#include "renderer.hpp"
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <string>

using namespace fly;

namespace fly::wyvern {
void measuredFold(Builder &b);
bool covers{};

// The old station and stretched cover geometry, retained for A/B measurement
// only. The lab target names the production implementation measuredFold.
void fold(Builder &b) {
    if (!covers) {
        measuredFold(b);
        return;
    }
    for (double side : {-1., 1.}) {
        for (double y : {.894, -.497}) {
            auto section = wingSection(2.65);
            double t = (section.leading - y) / section.chord();
            double h = section.level + section.chord() * (halfThickness(t, section.thickness) +
                                                          4 * section.camber * t * (1 - t) +
                                                          (.3 - t) * std::tan(section.incidence));
            V3 hub = {side * 2.65, y, h - .018};
            for (double dx : {-.046, .046}) {
                b.ellipsoid(rail, hub + east * dx, {.041, .146, .039}, 14, 7);
            }
            b.rod(steel, hub - north * .112, hub + north * .112, .027, .027, 10);
        }
    }
}
} // namespace fly::wyvern

namespace {
struct Samples {
    std::vector<double> us;

    void print(const char *label) {
        std::sort(us.begin(), us.end());
        auto q = [&](size_t percent) { return us[(us.size() - 1) * percent / 100]; };
        printf("%s %zu, p01 %.3f p50 %.3f p95 %.3f p99 %.3f us\n", label, us.size(), q(1), q(50),
               q(95), q(99));
    }
};

void startup(bool old) {
    wyvern::covers = old;
    wyvern::Builder b;
    b.vertices.reserve(3000);
    b.indices.reserve(12000);
    Samples s;
    for (int i = 0; i < 257; ++i) {
        b.vertices.clear();
        b.indices.clear();
        auto a = std::chrono::steady_clock::now();
        wyvern::fold(b);
        auto d = std::chrono::steady_clock::now() - a;
        s.us.push_back(std::chrono::duration<double, std::micro>(d).count());
    }
    printf("%zu vertices, %zu indices, %zu immutable bytes\n", b.vertices.size(), b.indices.size(),
           sizeof(wyvern::Vertex) * b.vertices.size() + sizeof(uint32_t) * b.indices.size());
    s.print(old ? "CPU covers" : "CPU fittings");
}

struct Pose {
    const char *name;
    V3 target;
    double azimuth, elevation, range, fov;
};

Scene sceneFor(Pose view) {
    Scene scene;
    Point origin{-4400., 9230., 950.};
    auto frame = launch(origin, rad(116), 0, 0);
    frame.pose = attitude(rad(116), 0, 0);
    scene.aircraft = airView(frame);
    scene.light.sun = orientation(rad(25), rad(37)).forward;
    scene.density = 195;
    scene.temporal = false;
    scene.camera = cockpitCamera(frame, rad(view.fov));
    scene.camera.axes = (frame.pose * attitude(rad(view.azimuth), rad(view.elevation))).axes();
    scene.camera.eye = origin + frame.pose * view.target - scene.camera.axes.forward * view.range;
    return scene;
}

void compare(Gpu &gpu, Renderer &r, Aircraft &old, const Terrain &terrain, Pose view,
             bool control) {
    printf("1920 x 1080 %s\n", view.name);
    auto scene = sceneFor(view);
    auto first = gpu.begin();
    r.record(first, 0, terrain, scene);
    gpu.finish(first);

    Frame slot;
    slot.create(gpu, 0);
    Samples shadow[2], colour[2], duration;
    // 40 warmups per variant. Reverse order each time within a submission.
    // Mark immediately after the depth clear, then after each unmodified pass.
    for (int i = -20; i < 512; ++i) {
        auto cmd = slot.begin();
        for (int j = 0; j < 4; ++j) {
            bool before = (j == 0 || j == 3) != (i % 2 != 0);
            auto &plane = before ? old : r.aircraft;
            double a = std::fmod((i * 2 + j / 2) * scene.aircraft.rpm * pi / 7200., 2 * pi);
            scene.aircraft.frontAngle = a;
            scene.aircraft.rearAngle = wyvern::rearOffset - a;
            beginDrawing(cmd, nullptr, &r.depth, true);
            vkCmdEndRendering(cmd);
            slot.mark("clear");
            plane.cast(cmd, 0, scene.camera, scene.aircraft);
            slot.mark("cast");
            plane.draw(cmd, 0, scene.camera, scene.aircraft, r.hdr, r.depth);
            slot.mark("draw");
        }
        slot.submit();
        slot.wait();
        if (slot.report.count != 12) {
            throw std::runtime_error("Missing GPU timestamps");
        }
        if (i < 0) {
            continue;
        }
        for (int j = 0; j < 4; ++j) {
            bool before = (j == 0 || j == 3) != (i % 2 != 0);
            shadow[before].us.push_back(slot.report.ms[3 * j + 1] * 1000.);
            colour[before].us.push_back(slot.report.ms[3 * j + 2] * 1000.);
            if (j % 2) {
                duration.us.push_back(shadow[0].us.back() + colour[0].us.back() -
                                      shadow[1].us.back() - colour[1].us.back());
            }
        }
    }
    shadow[1].print(control ? "identical cast" : "covers cast");
    colour[1].print(control ? "identical draw" : "covers draw");
    shadow[0].print("fittings cast");
    colour[0].print("fittings draw");
    duration.print("paired cast + draw change");
}

void capture(Gpu &gpu, Renderer &r, const Terrain &terrain, const std::string &prefix) {
    const Pose details[]{{"fittings", {-2.65, .73, -.359}, 91, -61, 1.22, 43},
                         {"pivot", {-2.65, .377, -.359}, 58, -24, .64, 32},
                         {"locks", {2.65, .685, -.69}, -84, 31, 1.1, 43},
                         {"starboard", {2.65, .643, -.359}, -65, -19, 1.65, 43},
                         {"port", wyvern::portCamera, 90, 8, 0, 60.440385}};
    Buffer pixels;
    auto size = r.final.extent;
    pixels.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    for (auto view : details) {
        auto cmd = gpu.begin();
        auto scene = sceneFor(view);
        r.record(cmd, 0, terrain, scene);
        r.final.readback(cmd, pixels);
        gpu.finish(cmd);
        auto filename = prefix + "-" + view.name + ".png";
        savePng(filename.c_str(), size, pixels);
        printf("%s, terrain adapted from © Kartverket (CC BY 4.0)\n", filename.c_str());
    }
}
} // namespace

int main(int argc, char **argv) try {
    bool control = argc == 2 && std::string(argv[1]) == "control";
    if (argc != 1 && !control &&
        (argc != 3 || (std::string(argv[1]) != "covers" && std::string(argv[1]) != "fittings"))) {
        throw std::runtime_error(
            "fold-gpu [control | covers OUTPUT_PREFIX | fittings OUTPUT_PREFIX]");
    }
    startup(true);
    startup(false);
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer r;
    wyvern::covers = argc == 3 && std::string(argv[1]) == "covers";
    r.create(gpu, field, {1920, 1080});
    if (argc == 3) {
        capture(gpu, r, field, argv[2]);
        return 0;
    }
    Aircraft before;
    wyvern::covers = !control;
    before.create(gpu, uniform(r.uniforms, r.uniforms.size / framesInFlight), r.sky.view,
                  r.shadow.field, r.clouds.shade, r.paint, r.panorama);
    if (control ? before.indexOffset != r.aircraft.indexOffset
                : before.indexOffset >= r.aircraft.indexOffset) {
        throw std::runtime_error("Check integration");
    }
    compare(gpu, r, before, field, {"chase", {0, -.30, .72}, -27, -9, 17, 45}, control);
    compare(gpu, r, before, field, {"port", wyvern::portCamera, 90, 8, 0, 60.440385}, control);
    compare(gpu, r, before, field, {"fold", {-3.1, -.28, -.43}, 120, -33, 3.8, 43}, control);
    return 0;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
