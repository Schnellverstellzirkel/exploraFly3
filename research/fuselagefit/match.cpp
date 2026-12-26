// Optional survey shot. The input is a fitted camera in airframe coordinates.
// No reference image or substitute geometry is loaded, only native game data.
#include "flight.hpp"
#include "png.hpp"
#include "renderer.hpp"
#include "wyvern.hpp"
#include <cstdio>
#include <fstream>
#include <stdexcept>
using namespace fly;

int main(int argc, char **argv) try {
    if (argc != 3) {
        throw std::runtime_error("fuselage-shot camera.txt frame.png");
    }
    std::ifstream in(argv[1]);
    VkExtent2D size{};
    double cx{}, cy{}, scale{}, invDistance{};
    V3 right, down, toward;
    in >> size.width >> size.height >> cx >> cy >> scale >> invDistance;
    for (auto v : {&right, &down, &toward}) {
        in >> v->x >> v->y >> v->z;
    }
    if (!in || !size.width || !size.height || size.width > 4096 || size.height > 4096 ||
        !(scale > 0) || !(invDistance > .001 && invDistance < .1) ||
        norm2(cross(right, down) + toward) > 1e-10) {
        throw std::runtime_error("Invalid or effectively orthographic survey camera");
    }

    Point origin{-4400., 9230., 1800.};
    auto frame = launch(origin, rad(116.));
    frame.pose = attitude(rad(116.), 0., 0.);
    frame.rotorPhase = rad(13.);
    Scene scene;
    scene.temporal = false; // Preserve the off-centre principal point instead of jitter.
    scene.aircraft = airView(frame);
    scene.aircraft.controls = {};
    auto intoWorld = frame.pose.axes();
    double d = 1. / invDistance;
    Camera camera;
    camera.eye = origin + intoWorld.world(toward) * d;
    camera.axes = {intoWorld.world(right), -intoWorld.world(toward), -intoWorld.world(down)};
    camera.verticalFov = 2. * std::atan(.5 * size.height / (scale * d));
    camera.offsetX = 1. - 2. * (cx + .5) / size.width;
    camera.offsetY = 1. - 2. * (cy + .5) / size.height;
    scene.camera = camera;
    scene.light.sun = orientation(rad(25.), rad(37.)).forward;
    scene.density = 195;

    // Check the production Lens contract for every vertex against the fitted
    // pinhole model before dispatch. Include the difference in pixel origins.
    auto lens = camera.lens(double(size.width) / size.height);
    double worst = 0.;
    for (const auto &v : wyvern::build().vertices) {
        V3 p = v.point.xyz();
        auto ndc = lens.project((origin + intoWorld.world(p)) - camera.eye);
        double factor = scale / (1. - dot(toward, p) * invDistance);
        double u = .5 * (ndc.x + 1.) * size.width - .5;
        double w = .5 * (ndc.y + 1.) * size.height - .5;
        worst = std::max(
            worst, std::hypot(u - cx - factor * dot(right, p), w - cy - factor * dot(down, p)));
    }
    if (!(worst < .001)) {
        throw std::runtime_error("Survey camera does not agree with game Lens");
    }

    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto cmd = gpu.begin();
    renderer.record(cmd, 0, field, scene);
    renderer.final.readback(cmd, copy);
    gpu.finish(cmd);
    savePng(argv[2], size, copy);
    std::printf("%ux%u, range %.2f m, VFOV %.3f deg, lens error %.6g px, terrain adapted from "
                "© Kartverket (CC BY 4.0)\n",
                size.width, size.height, d, deg(camera.verticalFov), worst);
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
