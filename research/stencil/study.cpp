#include "flight.hpp"
#include "png.hpp"
#include "renderer.hpp"
#include "stencil.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <string_view>

namespace fly {
// The lab build creates this alternate pipeline with the live hull descriptor layout.
Pass *plainStencils;
} // namespace fly

namespace {
using namespace fly;

struct View {
    std::string_view name;
    V3 target;
    double azimuth, elevation, range, fov;
};

constexpr View views[]{{"warning", {-.464, -.374, .963}, 90, -37, .85, 24},
                       {"bay", {-.12, .025, 1.31}, 100, -11, 4, 23},
                       {"quarter", {-.02, .34, 1.305}, 145, -19, 4, 23},
                       {"steps", {-.610, .069, .623}, 90, -15, 2.5, 28},
                       {"stepdoor", {-.651, .345, .678}, 90, -18, .92, 18},
                       {"oblique", {-.483, -.374, .963}, 37, -11, 1.15, 21},
                       {"jointangle", {-1.40, 1.50, -.49}, 154, -31, .75, 23},
                       {"starboard", {.610, .069, .623}, -90, -15, 2.5, 28},
                       {"inner", {-1.65, .069, -.392}, -90, -73, 4.1, 38},
                       {"outer", {-4.424, .521, -.365}, 0, -75, 1.2, 26},
                       {"joint", {-1.40, 1.50, -.49}, 180, -5, .61, 25},
                       {"cap", {-.5, .628, .96}, 97, -36, 1.3, 25},
                       {"wingtip", {-6.074, .12, -.38}, -180, 90, 2.6, 40},
                       {"tail", {-2., -6.183, .25}, -180, 90, 2.6, 40},
                       {"fire", {-.735, 2.1, .15}, 90, -4, 1.05, 29},
                       {"oil", {.735, 1.55, .29}, -90, -4, 1.05, 29},
                       {"oxygen", {-.35, -2.975, -.26}, 90, 13, 1.3, 29},
                       {"pins", {-.70, .125, -.04}, 90, -10, 1.2, 24},
                       {"widepilot", {-.53, .035, .732}, 104, -25, 2.9, 29},
                       {"chase", {0, -.30, .72}, -27, -9, 17, 45},
                       {"port", wyvern::portCamera, 90, 8, 0, 60.440385},
                       {"fin", wyvern::finCamera, 0, -12, 0, 60.440385}};

void report(const char *label, std::vector<double> &ms) {
    std::sort(ms.begin(), ms.end());
    auto at = [&](int p) { return ms[(ms.size() * p + 99) / 100 - 1]; };
    printf("  %s (%zu) p50 %.6f p95 %.6f p99 %.6f ms\n", label, ms.size(), at(50), at(95), at(99));
}

void startup(Gpu &gpu) {
    using Clock = std::chrono::steady_clock;
    auto elapsed = [](auto a, auto b) {
        return std::chrono::duration<double, std::milli>(b - a).count();
    };
    wyvern::Lettering type;
    std::vector<double> bake, transfer;
    for (int i = -10; i < 101; ++i) {
        auto a = Clock::now();
        wyvern::Stencil ink(type);
        auto b = Clock::now();
        Image image;
        size_t bytes = ink.atlas.size() * sizeof(wyvern::Stencil::Ink);
        image.upload(gpu, {ink.width, ink.width}, VK_FORMAT_R8G8B8A8_UNORM, ink.atlas.data(), bytes,
                     ink.levels);
        auto c = Clock::now();
        if (i == 0) {
            VkMemoryRequirements mem;
            vkGetImageMemoryRequirements(gpu.device, image.handle, &mem);
            printf("%zu bytes payload, %zu bytes image\n", bytes, size_t(mem.size));
        }
        if (i >= 0) {
            bake.push_back(elapsed(a, b));
            transfer.push_back(elapsed(b, c));
        }
    }
    report("CPU build", bake);
    report("upload wall", transfer);
}

void measureDraw(Gpu &gpu, Renderer &renderer, const Scene &scene, int pairs) {
    Frame frame;
    frame.create(gpu, 0, true);
    std::vector<double> plain, stamped, differences;
    auto &craft = renderer.aircraft;
    // Clusters of four alternating pairs balance order and clock drift.
    // The clear, initial scene and capture are outside each draw interval.
    for (int i = -32; i < pairs; i += 4) {
        auto cmd = frame.begin();
        for (int j = 0; j < 8; ++j) {
            bool enabled = ((j + (j >> 1) + i / 4) & 1);
            beginDrawing(cmd, nullptr, &renderer.depth, true);
            vkCmdEndRendering(cmd);
            frame.mark("clear");
            if (!enabled) {
                std::swap(plainStencils->pipeline, craft.hull.pipeline);
            }
            craft.draw(cmd, 0, scene.camera, scene.aircraft, renderer.hdr, renderer.depth);
            if (!enabled) {
                std::swap(plainStencils->pipeline, craft.hull.pipeline);
            }
            frame.mark(enabled ? "stamped" : "plain");
        }
        frame.submit();
        frame.wait();
        if (frame.report.count != 16) {
            throw std::runtime_error("Need GPU timestamps");
        }
        if (i < 0) {
            continue;
        }
        for (int j = 1; j < 16; j += 4) {
            bool first = frame.report.names[j][0] == 's';
            plain.push_back(frame.report.ms[first ? j + 2 : j]);
            stamped.push_back(frame.report.ms[first ? j : j + 2]);
            differences.push_back(stamped.back() - plain.back());
        }
    }
    report("plain", plain);
    report("stamped", stamped);
    report("paired difference", differences);
}
} // namespace

int main(int argc, char **argv) try {
    using namespace fly;
    Gpu gpu;
    gpu.open();
    printf("%s\n", gpu.properties.deviceName);
    if (argc == 2 && std::string_view(argv[1]) == "startup") {
        startup(gpu);
        return 0;
    }
    if (argc < 5) {
        throw std::runtime_error("stencil-study DIRECTORY WIDTH PAIRS VIEW ... | startup");
    }
    int width = std::atoi(argv[2]), pairs = std::atoi(argv[3]);
    if (width < 256 || width > 3840 || width % 16 || pairs < 0 || pairs > 2048 || pairs % 4) {
        throw std::runtime_error("Width must be a multiple of 16, pairs a multiple of 4");
    }
    VkExtent2D size{uint32_t(width), uint32_t(width * 9 / 16)};
    Terrain field;
    field.loadFjord();
    Pass plain;
    plainStencils = &plain;
    Renderer renderer;
    renderer.create(gpu, field, size);
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    for (int arg = 4; arg < argc; ++arg) {
        auto view = std::find_if(std::begin(views), std::end(views),
                                 [&](const auto &v) { return v.name == argv[arg]; });
        if (view == std::end(views)) {
            throw std::runtime_error("Unknown view");
        }
        Point origin{-4400, 9230, 950};
        auto flight = launch(origin, rad(116), 0., 0.);
        flight.pose = attitude(rad(116), 0., 0.);
        flight.rotorPhase = rad(13.);
        Scene scene;
        scene.aircraft = airView(flight);
        scene.light.sun = orientation(rad(25), rad(37)).forward;
        scene.density = 195;
        scene.temporal = false;
        scene.camera = cockpitCamera(flight, rad(view->fov));
        auto look = flight.pose * attitude(rad(view->azimuth), rad(view->elevation));
        scene.camera.axes = look.axes();
        scene.camera.eye =
            origin + flight.pose * view->target - scene.camera.axes.forward * view->range;
        auto cmd = gpu.begin();
        renderer.record(cmd, 0, field, scene);
        renderer.final.readback(cmd, copy);
        gpu.finish(cmd);
        auto name = std::string(argv[1]) + "/" + argv[arg] + ".png";
        savePng(name.c_str(), size, copy);
        printf("%s %ux%u terrain adapted from © Kartverket (CC BY 4.0)\n", name.c_str(), size.width,
               size.height);
        if (pairs) {
            measureDraw(gpu, renderer, scene, pairs);
        }
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
