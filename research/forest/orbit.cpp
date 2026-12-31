#include "views.hpp"
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <stdexcept>
using namespace fly;

int main(int argc, char **argv) try {
    std::string_view mode = argc == 5 ? argv[4] : "";
    bool crossing = mode == "crossing";
    bool zoom = mode == "zoom" || mode == "spruce" || mode == "pine";
    if (argc != 4 && !crossing && !zoom) {
        throw std::runtime_error("forest-orbit FILE.rgba WIDTH HZ [crossing|zoom|spruce|pine]");
    }
    auto width = uint32_t(std::atoi(argv[2]));
    int hz = std::atoi(argv[3]);
    if (width < 160 || width > 3840 || width % 32 || hz < 1 || hz > 240) {
        throw std::runtime_error("Bad width or rate");
    }
    VkExtent2D size{width, 9 * width / 16};
    auto ref = reference("olden");
    Terrain field;
    field.load({&ref.map, 1}, 1);
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Frames queue;
    queue.create(gpu);
    Buffer copy[framesInFlight];
    size_t bytes = size.width * size.height * 4ull;
    for (auto &b : copy) {
        b.create(gpu, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    }
    auto *file = std::fopen(argv[1], "wb");
    if (!file) {
        throw std::runtime_error("Cannot record orbit");
    }
    auto scene = ref.scene;
    scene.sensor.automatic = true;
    renderer.optics.prime();
    // Ease through the central trunk and hold the final site. Filming
    // positions are fixed in the survey, independent of vegetation LOD.
    constexpr int pre = 6;
    int total = hz * 7;
    for (int i = -pre; i < total + int(framesInFlight); i++) {
        unsigned index = (i + pre) % framesInFlight;
        auto &slot = queue.slots[index];
        slot.wait();
        if (i >= int(framesInFlight) && std::fwrite(copy[index].ptr, 1, bytes, file) != bytes) {
            throw std::runtime_error("Cannot write frame");
        }
        if (i >= total) {
            continue;
        }
        double t = std::max(i, 0) / double(hz);
        auto ease = [&](double start, double end) {
            double u = std::clamp((t - start) / (end - start), 0., 1.);
            return u * u * (3. - 2. * u);
        };
        double sweep = ease(0., 6.7), dive = ease(2.4, 6.1);
        auto axes = orientation(rad(238. + 48. * sweep), rad(-12. + 5. * sweep - 14. * dive));
        Point centre{3979.094 + .11 * dive, 1423.844 - 1.42 * dive, 3.54 - .37 * dive};
        double distance = 5.7 - 2.5 * sweep - 1.64 * dive;
        scene.camera = {centre - axes.forward * distance, axes, rad(47.39)};
        if (crossing) {
            double u = ease(.5, 6.7);
            double travel = 4. * t + 1.4 * t * t;
            auto view = orientation(rad(267. - 31. * u), rad(9.5 - 40. * ease(.75, 5.4)),
                                    rad(4. * std::sin(pi * u)));
            scene.camera = {
                {5831. - travel, 3224.2 - .24 * u * travel, 314.5 + 3. * t + .68 * t * t},
                view,
                rad(54.)};
        }
        if (zoom) {
            // Fixed nodal point. Project the same ray throughout a
            // sixfold change in magnification, including the return.
            double m = std::pow(6., ease(.25, 3.25) - ease(3.75, 6.75));
            auto view = orientation(rad(110.), rad(-4.));
            Point eye = Point{5397.719, 2890.031, 184.3} - view.forward * 6.5;
            if (mode == "spruce") {
                eye = Point{5401.844, 2892.469, 194.3} -
                      orientation(rad(83.), rad(-18.)).forward * 3.65;
                view = orientation(rad(90.), rad(-22.));
            } else if (mode == "pine") {
                eye = Point{5395.906, 2888.156, 186.7} -
                      orientation(rad(42.), rad(-16.)).forward * 3.6;
                view = orientation(rad(52.), rad(-19.));
            }
            scene.camera = {eye, view, 2. * std::atan(std::tan(rad(28.)) / m)};
        }
        scene.time = t;
        auto cmd = slot.begin();
        renderer.record(cmd, slot.index, field, scene, &slot);
        renderer.final.readback(cmd, copy[index]);
        slot.submit();
    }
    queue.drain();
    if (std::fclose(file) != 0) {
        throw std::runtime_error("Incomplete orbit");
    }
    return 0;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
