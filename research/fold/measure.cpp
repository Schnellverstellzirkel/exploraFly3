#include "flight.hpp"
#include "foil.hpp"
#include "fold.hpp"
#include "mount.hpp"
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

#ifdef FOLD_RELEASE
void releasedFold(Builder &b);

void fold(Builder &b) {
    (covers ? releasedFold : measuredFold)(b);
}
#else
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
#endif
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
    s.print(old ? "CPU reference" : "CPU fittings");
}

struct Pose {
    const char *name;
    V3 target;
    double azimuth, elevation, range, fov;
    bool port{};
};

constexpr Pose portView{"port", {}, 0, 0, 0, 60.440385, true};

Scene sceneFor(Pose view, double deployment = 0.) {
    Scene scene;
    Point origin{-4400., 9230., 950.};
    auto frame = launch(origin, rad(116), 0, 0);
    frame.pose = attitude(rad(116), 0, 0);
    scene.aircraft = airView(frame);
    scene.aircraft.boost = deployment;
    scene.light.sun = orientation(rad(25), rad(37)).forward;
    scene.density = 195;
    scene.temporal = false;
    if (view.port) {
        scene.camera = mount(Mount::port).camera(scene.aircraft, rad(view.fov));
        return scene;
    }
    scene.camera = cockpitCamera(frame, rad(view.fov));
    scene.camera.axes = (frame.pose * attitude(rad(view.azimuth), rad(view.elevation))).axes();
    scene.camera.eye = origin + frame.pose * view.target - scene.camera.axes.forward * view.range;
    return scene;
}

void compare(Gpu &gpu, Renderer &r, Aircraft &old, const Terrain &terrain, Pose view,
             bool control) {
    printf("1920 x 1080 %s\n", view.name);
#ifdef FOLD_RELEASE
    // Both meshes use the same fully deployed wing, including its sweep shader.
    auto scene = sceneFor(view, 1.);
#else
    auto scene = sceneFor(view);
#endif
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
    shadow[1].print(control ? "identical cast" : "reference cast");
    colour[1].print(control ? "identical draw" : "reference draw");
    shadow[0].print("fittings cast");
    colour[0].print("fittings draw");
    duration.print("paired cast + draw change");
}

// An overhead orthogonal view preserves angles in the plane of the sweep
// drive. Recover the enamel key direction from rendered pixels, independent
// of the vertex transform and its CPU equivalent.
double keyAngle(const Buffer &pixels, VkExtent2D size, int side) {
    auto rgba = static_cast<const uint8_t *>(pixels.ptr);
    double sx = 0, sy = 0;
    int count = 0;
    for (uint32_t j = 0; j < size.height; ++j) {
        double y = j + .5 - .5 * size.height;
        if (std::abs(y) > 95) {
            continue;
        }
        for (uint32_t i = 0; i < size.width; ++i) {
            double x = side * (i + .5 - .5 * size.width), d2 = x * x + y * y;
            if (x < 0 || d2 < 90 * 90 || d2 > 180 * 180) {
                continue;
            }
            auto p = rgba + 4 * (j * size.width + i);
            if (p[0] > p[1] + 12 && p[1] > p[2] + 30) {
                sx += x;
                sy += y;
                ++count;
            }
        }
    }
    if (count < 350) {
        throw std::runtime_error("Sweep key missing in capture");
    }
    return deg(std::atan2(sy, sx));
}

void capture(Gpu &gpu, Renderer &r, const Terrain &terrain, const std::string &prefix, bool sweep) {
    const Pose details[]{{"fittings", {-2.65, .73, -.359}, 91, -61, 1.22, 43},
                         {"pivot", {-2.65, .377, -.359}, 58, -24, .64, 32},
                         {"locks", {2.65, .685, -.69}, -84, 31, 1.1, 43},
                         {"starboard", {2.65, .643, -.359}, -65, -19, 1.65, 43},
                         portView};
    Buffer pixels;
    auto size = r.final.extent;
    pixels.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto render = [&](Pose view, double boost, const std::string &name) {
        auto cmd = gpu.begin();
        auto scene = sceneFor(view, boost);
        r.record(cmd, 0, terrain, scene);
        r.final.readback(cmd, pixels);
        gpu.finish(cmd);
        auto filename = prefix + "-" + name + ".png";
        savePng(filename.c_str(), size, pixels);
        printf("%s, terrain adapted from © Kartverket (CC BY 4.0)\n", filename.c_str());
    };
    if (!sweep) {
        for (auto view : details) {
            render(view, 0, view.name);
        }
        return;
    }
    // Sample deployment through the real surge command at 240 Hz. Keep the
    // inspection pose fixed so only the mechanism moves in each top view.
    auto frame = launch({-4400., 9230., 950.}, rad(116));
    Pilot pilot;
    pilot.surge = true;
    std::array<double, 5> deployment{};
    for (int tick = 0; tick <= 276; ++tick) {
        if (tick) {
            integrate(frame, pilot, {}, 1. / 240.);
        }
        if (tick % 69 == 0) {
            deployment[tick / 69] = airView(frame).boost;
        }
    }
    double maximum = 0;
    for (int side : {-1, 1}) {
        Pose top{side < 0 ? "port" : "starboard", {side * 2.65, .56, -.354}, 0, -90, .52, 40};
        for (int i = 0; i <= 4; ++i) {
            double t = i * .25;
            render(top, deployment[i], top.name + std::to_string(i * 25));
            double angle = keyAngle(pixels, size, side);
            maximum = std::max(maximum, std::abs(angle - t * 15.));
            printf("%s at %.0f%%, expected %.3f deg, measured %.3f deg\n", top.name, 100 * t,
                   15 * t, angle);
        }
    }
    render({"joint", {2.65, .6, -.354}, -95, -36, 1.26, 43}, 1, "joint");
    render(portView, 1, "port");
    if (maximum > .35) {
        throw std::runtime_error("Unexpected rendered sweep direction");
    }
}
} // namespace

int main(int argc, char **argv) try {
    bool control = argc == 2 && std::string(argv[1]) == "control";
    bool sweep = argc == 3 && std::string(argv[1]) == "sweep";
    if (argc != 1 && !control && !sweep &&
        (argc != 3 || (std::string(argv[1]) != "covers" && std::string(argv[1]) != "fittings"))) {
        throw std::runtime_error(
            "fold-gpu [control | covers PREFIX | fittings PREFIX | sweep PREFIX]");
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
        capture(gpu, r, field, argv[2], sweep);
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
    compare(gpu, r, before, field, portView, control);
    compare(gpu, r, before, field, {"fold", {-3.1, -.28, -.43}, 120, -33, 3.8, 43}, control);
    return 0;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
