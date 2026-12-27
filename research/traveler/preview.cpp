#include "approach.hpp"
#include "png.hpp"
#include <cstdio>
#include <cstdlib>

int main(int argc, char **argv) {
    using namespace fly;
    if (argc < 2) {
        std::fprintf(stderr, "usage: traveler-probe output.png [time] [samples] [width] [glasses] "
                             "[multi-draw] [x y agl heading pitch vfov]\n");
        return 2;
    }
    auto t = argc > 2 ? std::atof(argv[2]) : 13.;
    auto n = argc > 3 ? std::max(1, std::atoi(argv[3])) : 12;
    auto width = argc > 4 ? unsigned(std::atoi(argv[4])) : 1920u;
    bool recording = argc <= 5 || std::atoi(argv[5]);
    Gpu gpu;
    gpu.open();
    if (argc > 6 && !std::atoi(argv[6])) {
        gpu.multiIndirect = false;
    }
    VkExtent2D size{width, width * 9 / 16};
    CameraPipeline camera;
    camera.allocateSensor(gpu, size);
    camera.createOptics(gpu);
    Approach approach;
    approach.create(gpu, camera);
    auto &sun = approach.sun;
    std::printf("%u solar pages %ux%u pixels, %u triangles, %u tree projections\n", sun.used,
                sun.tiles.extent.width, sun.tiles.extent.height, sun.triangles, sun.crowns);
    auto view = approach.sample(t);
    if (argc > 7) {
        if (argc != 13) {
            return 2;
        }
        double x = std::atof(argv[7]), y = std::atof(argv[8]);
        double z = approach.ground.height(x, y) + std::atof(argv[9]);
        view.camera = {{x, y, z},
                       orientation(rad(std::atof(argv[10])), rad(std::atof(argv[11]))),
                       rad(std::atof(argv[12])),
                       .025};
        view.cabin = {};
    }
    Buffer image;
    image.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Frames queue;
    queue.create(gpu, true);
    for (int i = 0; i < n; ++i) {
        auto &f = queue.slots[i % framesInFlight];
        f.wait();
        f.begin();
        approach.record(f, camera, view, t, recording);
        if (i == n - 1) {
            camera.final.readback(f.cmd, image);
        }
        f.submit();
    }
    queue.drain();
    auto &report = queue.slots[(n - 1) % framesInFlight].report;
    for (unsigned i = 0; i < report.count; i++) {
        std::printf("%s %.3f ms ", report.names[i], report.ms[i]);
    }
    std::puts("");
    savePng(argv[1], size, image);
}
