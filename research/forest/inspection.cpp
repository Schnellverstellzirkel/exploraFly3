#include "views.hpp"
#include "png.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
using namespace fly;

namespace {
using Clock = std::chrono::steady_clock;

double elapsed(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

struct Run {
    const char *name;
    double x, y, agl, yaw, tilt;
};

constexpr Run cases[]{{"old", 0, 0, 0, 0, 0},
                      {"valley", 5384., 2890., 12., 272., -6.},
                      {"strip", 3991., 1402., 4., 344., -6.},
                      {"stand", 5384., 2890., 10., 98., -12.},
                      {"treetop", 5384., 2890., 31., 98., -45.},
                      {"slope", 5384., 2890., 133., 98., -47.},
                      {"farm", 5030., 4140., 25., 160., -18.}};
} // namespace

int main(int argc, char **argv) try {
    if (argc < 2) {
        throw std::runtime_error("inspection OUTPUT_PREFIX [count width case]");
    }
    int frames = argc > 2 ? std::atoi(argv[2]) : 8;
    uint32_t width = argc > 3 ? unsigned(std::atoi(argv[3])) : 1280u;
    std::string_view only = argc > 4 ? argv[4] : "";
    if (width < 64 || width > 4096 || frames < 1 || frames > 10000) {
        throw std::runtime_error("Bad run length or width");
    }
    auto start = Clock::now();
    auto ref = reference("olden");
    VkExtent2D size{width, width * 786 / 1280};
    Terrain field;
    field.load({&ref.map, 1}, 1);
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Frames queue;
    queue.create(gpu);
    printf("setup %.1f ms\n", elapsed(start));
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    for (auto camera : cases) {
        if (!only.empty() && only != camera.name) {
            continue;
        }
        Scene scene = ref.scene;
        if (camera.agl > 0.) {
            double h = field.elevation(camera.x, camera.y);
            scene.camera = {{camera.x, camera.y, camera.agl + h},
                            orientation(rad(camera.yaw), rad(camera.tilt)),
                            rad(47.392755)};
            scene.density = 168.;
        }
        auto eye = scene.camera.eye;
        std::vector<double> cpu, forest, gputotal;
        for (int i = 0; i < frames + 4; ++i) {
            auto &slot = queue.slots[i % framesInFlight];
            slot.wait();
            if (i >= 4) {
                gputotal.push_back(slot.report.total);
                double time = 0;
                for (unsigned j = 0; j < slot.report.count; ++j) {
                    if (std::string_view(slot.report.names[j]) == "forest") {
                        time += slot.report.ms[j];
                    }
                }
                forest.push_back(time);
            }
            auto before = Clock::now();
            scene.time = i / 120.;
            auto cmd = slot.begin();
            renderer.record(cmd, slot.index, field, scene, &slot);
            if (i >= 4) {
                cpu.push_back(elapsed(before));
            }
            if (i == frames + 3) {
                renderer.final.readback(cmd, copy);
            }
            slot.submit();
        }
        queue.drain();
        if (std::string_view(argv[1]) != "-") {
            auto path = std::string(argv[1]) + "-" + camera.name + ".png";
            savePng(path.c_str(), size, copy);
        }
        auto s = renderer.forest.stats;
        printf("%s (%.2f %.2f %.2f) forest %u pages, %u candidates, %u meshes, %u draws",
               camera.name, eye.x, eye.y, eye.z, s.pages, s.candidates, s.meshes, s.draws);
        auto show = [&](std::vector<double> &x, const char *name) {
            std::sort(x.begin(), x.end());
            printf(" | %s %.4f/%.4f", name, x[frames / 2], x[frames * 95 / 100]);
        };
        show(cpu, "record");
        show(forest, "forest");
        show(gputotal, "GPU");
        puts(" ms p50/p95");
        fflush(stdout);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
