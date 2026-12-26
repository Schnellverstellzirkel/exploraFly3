#include "views.hpp"
#include "erosion.hpp"
#include "png.hpp"
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
using namespace fly;
constexpr const char *names[] = {"base", "direct", "local", "capture", "stable"};

Scene flight(std::string_view kind, const Terrain &field, const Lakes &lakes, double angle) {
    auto scene = reference("vatn").scene;
    bool grazing = kind == "grazing", far = kind == "far", grass = kind == "grass";
    double x = (grass ? 4890. : -7040.) + 56. * std::sin(angle);
    double y = (grass ? 4800. : -4800.) + 48. * std::cos(angle);
    auto h = erosion::ground(field, x, y, lakes.water, .25);
    auto &c = scene.camera;
    c.eye = {x, y, h.height + (far ? 980. : 10.)};
    c.verticalFov = rad(61. + 24. * std::cos(2. * angle));
    c.axes = orientation(rad(275.) + angle, rad(grazing ? -7. : -61.) + .13 * std::sin(angle),
                         .2 * std::sin(3 * angle));
    scene.light = {orientation(rad(75.), rad(32.)).forward, 12};
    scene.density = 168.;
    scene.temporal = false;
    return scene;
}

void times(const Gpu &gpu, const Terrain &field, const Lakes &lakes, std::string_view kind,
           Renderer &renderer, int count) {
    if (!gpu.timerBits || count < 1 || count > 10000) {
        throw std::runtime_error("Need GPU timestamps and correct sample count");
    }
    Frame frame;
    frame.create(gpu, 0);
    renderer.erosionCount = 3;
    std::vector<double> elapsed[5];
    for (int i = -36; i < count; ++i) {
        auto scene = flight(kind, field, lakes, 2. * pi * i / count);
        renderer.erosionFirst = (i + 36) % 3;
        renderer.record(frame.begin(), 0, field, scene, &frame);
        frame.submit();
        frame.wait();
        if (i < 0) {
            continue;
        }
        for (unsigned j = 0; j < frame.report.count; ++j) {
            for (int k = 0; k < 5; k++) {
                if (std::string_view(frame.report.names[j]) == names[k]) {
                    elapsed[k].push_back(frame.report.ms[j] * 1000.);
                }
            }
        }
    }
    for (int k = 0; k < 5; k++) {
        auto &q = elapsed[k];
        if (!q.empty()) {
            std::sort(q.begin(), q.end());
            auto sample = [&](int p) { return q[q.size() * p / 100]; };
            printf("%s %zu GPU us p50 %.3f p95 %.3f p99 %.3f\n", names[k], q.size(), sample(50),
                   sample(95), sample(99));
        }
    }
}
} // namespace

int main(int argc, char **argv) try {
    bool sweep = argc == 5 && std::string_view(argv[4]) == "sweep";
    if (argc != 4 && !sweep) {
        throw std::runtime_error(
            "erosion-normal near|grazing|grass|far|vatn|olden time|view COUNT|PREFIX");
    }
    std::string_view kind = argv[1];
    bool registered = kind == "vatn" || kind == "olden",
         timing = std::string_view(argv[2]) == "time";
    if ((!registered && kind != "near" && kind != "grazing" && kind != "grass" && kind != "far") ||
        (!timing && std::string_view(argv[2]) != "view") || (registered && timing)) {
        throw std::runtime_error("Use view for a named photo, time or view for a flight");
    }
    auto v = reference(kind == "grass" || kind == "olden" ? "olden" : "vatn");
    Terrain field;
    field.load({&v.map, 1}, 1);
    Lakes lakes;
    if (!registered) {
        lakes.find(field);
        v.scene = flight(kind, field, lakes, 0.);
        v.extent = timing ? VkExtent2D{1920, 1080} : VkExtent2D{1024, 576};
    }
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, v.extent);
    renderer.erosionDirectional = sweep;
    if (sweep) {
        puts("Sweep comparison · base unchanged, direct uses the cache, local uses two directional "
             "taps");
    }
    if (timing) {
        times(gpu, field, lakes, kind, renderer, std::atoi(argv[3]));
        return 0;
    }
    v.scene.temporal = false;
    Buffer copy;
    copy.create(gpu, 4ull * v.extent.width * v.extent.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                true);
    for (int k = 0; k < 3; k++) {
        renderer.erosionFirst = k;
        for (bool mask : {false, true}) {
            if (mask && !registered) {
                continue;
            }
            v.scene.surfaceMask = mask;
            auto cmd = gpu.begin();
            renderer.record(cmd, 0, field, v.scene);
            renderer.final.readback(cmd, copy);
            gpu.finish(cmd);
            std::string output =
                std::string(argv[3]) + "-" + names[k] + (mask ? "-mask.png" : ".png");
            savePng(output.c_str(), v.extent, copy);
            printf("%s · camera %.3f %.3f %.3f · adapted from ©Kartverket CC BY 4.0\n",
                   output.c_str(), v.scene.camera.eye.x, v.scene.camera.eye.y,
                   v.scene.camera.eye.z);
        }
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
