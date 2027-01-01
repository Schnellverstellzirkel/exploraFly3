#include "approach.hpp"
#include "look_offset.hpp"
#include "png.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

// Exercise the game's free look and the complete rendering path. Settle
// each look, or retain consecutive frames of a single glance at 30 Hz.
int main(int argc, char **argv) {
    using namespace fly;
    if (argc < 4) {
        std::fprintf(stderr, "usage: deck output-dir width glasses [1=motion 2=panel 3=cowl]\n");
        return 2;
    }
    const auto width = unsigned(std::atoi(argv[2]));
    const bool glasses = std::atoi(argv[3]);
    const int mode = argc > 4 ? std::atoi(argv[4]) : 0;
    const bool sequence = mode == 1;
    VkExtent2D extent{width, width * 9 / 16};
    Gpu gpu;
    gpu.open();
    CameraPipeline camera;
    camera.allocateSensor(gpu, extent);
    camera.createOptics(gpu);
    Approach approach;
    approach.create(gpu, camera);
    Frames queue;
    queue.create(gpu, true);
    Buffer image;
    image.create(gpu, 4ull * extent.width * extent.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    std::printf("%lu cabin vertices, %u triangles\n", approach.firstIndex / 48, approach.count / 3);
    auto run = [&](const char *name, int x, int y, double zoom = 1., bool left = false) {
        LookOffset look;
        auto move = [&](int i, int dx, int dy) {
            double t = 13. + i / 30.;
            auto view = approach.sample(t);
            if (dx || dy) {
                look.push(1000 + i * 33, dx, dy);
            }
            look.apply(view.camera, 33333333, 1000 + i * 33, .0022, glasses);
            view.camera.verticalFov = 2. * std::atan(std::tan(view.camera.verticalFov * .5) / zoom);
            if (mode == 3) {
                // Turn the whole aircraft about the cabin origin. Keep the
                // sun in the field frame and shift the eye in the cabin.
                auto turn = left ? orientation(rad(-46.), rad(-7.), rad(-8.))
                                 : orientation(rad(52.), 0., rad(9.));
                auto rotate = [&](Axes a) {
                    return Axes{turn.world(a.right), turn.world(a.forward), turn.world(a.up)};
                };
                V3 offset = view.camera.eye - view.cabin.centre;
                offset += view.cabin.axes.world({left ? -.064 : .073, .011, .029});
                view.camera.eye = view.cabin.centre + turn.world(offset);
                view.camera.axes = rotate(view.camera.axes);
                view.cabin.axes = rotate(view.cabin.axes);
            }
            return view;
        };
        if (!sequence) {
            move(-30, x, y);
            for (int i = -29; i < 0; ++i) {
                move(i, 0, 0);
            }
        }
        std::vector<double> cost;
        int n = sequence ? 30 : 16;
        for (int i = 0; i < n; ++i) {
            bool start = sequence && i == 3;
            auto view = move(i, start ? x : 0, start ? y : 0);
            auto &f = queue.slots[i % framesInFlight];
            f.wait();
            f.begin();
            approach.record(f, camera, view, 13. + i / 30., glasses);
            bool retain = sequence || i == n - 1;
            if (retain) {
                camera.final.readback(f.cmd, image);
            }
            f.submit();
            f.wait();
            for (uint32_t j = 0; j < f.report.count; ++j) {
                if (i >= 4 && std::string(f.report.names[j]) == "cabin") {
                    cost.push_back(f.report.ms[j]);
                }
            }
            if (retain) {
                std::string path = std::string(argv[1]) + "/" + name;
                if (sequence) {
                    path += std::to_string(i + 100);
                }
                savePng((path + ".png").c_str(), extent, image);
            }
        }
        std::sort(cost.begin(), cost.end());
        std::printf("%s %.4f ms median, %.4f max\n", name, cost.at(cost.size() / 2), cost.back());
        queue.drain();
    };
    if (sequence) {
        run("turn", 114, 226);
    } else if (mode == 2) {
        run("pilot", -35, 185);
        run("radios", 150, 191);
    } else if (mode == 3) {
        run("left-crown", 62, 99, 1.42, true);
        run("left-tip", 127, 98, 2.4, true);
        run("right-crown", 62, 99, 1.42);
        run("right-tip", 127, 98, 2.4);
    } else {
        run("forward", 0, 0);
        run("panel", 105, 167);
        run("stack", 240, 218);
        run("column", 61, 336);
        run("port", -440, 285);
        run("wing", -500, 94);
        run("starboard", 500, 60);
        run("ceiling", 160, -308);
        run("right", 423, 230);
        run("instruments", 94, 210, 2.);
    }
}
