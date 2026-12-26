#include "views.hpp"
#include "png.hpp"
#include <cstdlib>
#include <cstdio>
using namespace fly;

int main(int argc, char **argv) try {
    if (argc < 3) {
        throw std::runtime_error("reference VIEW FILE [MASK [scale]]");
    }
    auto v = reference(argv[1]);
    int scale = argc > 4 ? std::atoi(argv[4]) : 1;
    if (scale < 1 || scale > 4) {
        throw std::runtime_error("Expected scale 1..4");
    }
    VkExtent2D size{v.extent.width * scale, v.extent.height * scale};
    v.scene.density = std::min(320., v.scene.density * std::sqrt(double(scale)));
    Terrain field;
    if (std::string_view(argv[1]) == "tafjord") {
        field.loadSurvey(v.map);
    } else {
        field.load({&v.map, 1}, 1);
    }
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto render = [&](const char *output, bool mask) {
        v.scene.surfaceMask = mask;
        auto cmd = gpu.begin();
        int n = renderer.record(cmd, 0, field, v.scene);
        renderer.final.readback(cmd, copy);
        gpu.finish(cmd);
        savePng(output, size, copy);
        printf("%s · %ux%u · %d terrain patches · adapted from ©Kartverket (CC BY 4.0)\n", output,
               size.width, size.height, n);
    };
    render(argv[2], false);
    if (argc > 3 && std::string_view(argv[3]) != "-") {
        render(argv[3], true);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
