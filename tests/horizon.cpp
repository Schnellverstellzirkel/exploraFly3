#include "sky.hpp"
#include "png.hpp"
#include <cstdio>
#include <cstdlib>
#include <exception>
using namespace fly;

int main(int argc, char **argv) try {
    Gpu gpu;
    gpu.open();
    Sky sky;
    sky.create(gpu);
    constexpr VkExtent2D size{1024, 576};
    Camera camera{{0, 0, 1540.}, orientation(rad(0), rad(10)), rad(50)};
    Light source;
    source.sun = orientation(rad(21), rad(argc > 2 ? atof(argv[2]) : 5.5)).forward;
    auto frame = sky.frame(camera, double(size.width) / size.height, source);
    Image final;
    final.create(gpu, size, VK_FORMAT_R8G8B8A8_UNORM,
                 VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_STORAGE_BIT);
    Buffer copy;
    copy.create(gpu, size.width * size.height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Pass display;
    display.compute(gpu, "horizon.comp", {texture(sky.view, gpu.linear), output(final)},
                    sizeof(SkyFrame));
    auto cmd = gpu.begin();
    sky.draw(cmd, frame, argc > 3 ? atoi(argv[3]) : 32);
    final.transition(cmd, storeOnly);
    display.bind(cmd, 0, &frame);
    vkCmdDispatch(cmd, (size.width + 7) / 8, (size.height + 7) / 8, 1);
    final.readback(cmd, copy);
    gpu.finish(cmd);
    auto bytes = static_cast<unsigned char *>(copy.ptr);
    unsigned dark = 0, light = 0;
    for (size_t i = 0; i < copy.size; i += 4) {
        if (bytes[i + 3] != 255) {
            return 2;
        }
        dark += bytes[i] < 35;
        light += bytes[i] > 250;
    }
    printf("Horizon · %u dark and %u bright red samples\n", dark, light);
    if (argc > 1) {
        savePng(argv[1], size, copy);
    }
    return light > 0 || argc > 2 ? 0 : 1;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
