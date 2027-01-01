// Time the actual terrain, shadow, foliage and shading paths on the
// same massif through a range of projected ground footprints.
#include "png.hpp"
#include "renderer.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace fly;
namespace {
struct Samples {
    std::vector<double> stages[5];
    void collect(const Times &r) {
        double totals[5] = {0., 0., 0., 0., r.total};
        for (unsigned i = 0; i < r.count; i++) {
            std::string_view stage = r.names[i];
            if (stage == "land") {
                totals[0] += r.ms[i];
            }
            if (stage == "depth") {
                totals[1] += r.ms[i];
            }
            if (stage == "ridge light") {
                totals[2] += r.ms[i];
            }
            if (stage == "forest") {
                totals[3] += r.ms[i];
            }
        }
        for (unsigned i = 0; i < 5; i++) {
            stages[i].push_back(totals[i]);
        }
    }
    void report(int range) {
        std::printf("%d", range);
        for (auto &s : stages) {
            std::sort(s.begin(), s.end());
            std::printf(" %.5f", s[s.size() / 2]);
        }
        auto &s = stages[4];
        std::printf(" %.5f\n", s[std::lround((s.size() - 1) * .95)]);
    }
};
} // namespace

int main(int argc, char **argv) try {
    if (argc < 2 || argc > 4) {
        throw std::invalid_argument("wall-pass frames [height [png-prefix]]");
    }
    int n = std::atoi(argv[1]);
    int height = argc > 2 ? std::atoi(argv[2]) : 1080;
    if (n < 1 || n > 4096 || height < 90 || height > 2160) {
        throw std::out_of_range("Bad dimensions");
    }
    VkExtent2D size{uint32_t(16 * height / 9), uint32_t(height)};
    Gpu gpu;
    gpu.open();
    const char *name = "assets/fjord.efh";
    Terrain field;
    field.load({&name, 1}, 1);
    Renderer renderer;
    renderer.create(gpu, field, size);
    Frames queue;
    queue.create(gpu);
    Buffer copy;
    if (argc == 4) {
        copy.create(gpu, size.width * size.height * 4ull, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    }
    Scene scene;
    scene.light.sun = orientation(rad(193.1), rad(51.4)).forward;
    scene.light.exposure = 9.35;
    scene.density = 168;
    scene.camera.axes = orientation(rad(47.71912), rad(9.41393));
    scene.camera.verticalFov = rad(41.);
    const Point target =
        Point{4346.41362, -15050.59864, 934.43419} + scene.camera.axes.forward * 10.;
    std::printf("range land depth ridge forest gpu p95\n");
    for (int range : {5500, 2000, 500, 100, 20}) {
        auto origin = target - scene.camera.axes.forward * range;
        Samples result;
        constexpr int warm = 18;
        constexpr int latency = framesInFlight;
        for (int tick = -warm; tick < n + latency; tick++) {
            auto &slot = queue.slots[(tick + warm) % latency];
            slot.wait();
            if (tick >= latency) {
                result.collect(slot.report);
            }
            if (tick >= n) {
                continue;
            }
            double offset = std::min(.89, range * .00087) * (std::max(0, tick) - .5 * (n - 1));
            scene.time = std::max(0, tick) / 120.;
            scene.camera.eye = origin + scene.camera.axes.right * offset;
            auto cmd = slot.begin();
            renderer.record(cmd, slot.index, field, scene, &slot);
            if (argc == 4 && tick == n / 2) {
                renderer.final.readback(cmd, copy);
            }
            slot.submit();
        }
        result.report(range);
        if (argc == 4) {
            savePng((std::string(argv[3]) + std::to_string(range) + ".png").c_str(), size, copy);
        }
    }
    std::fprintf(stderr, "Terrain adapted from © Kartverket under CC BY 4.0\n");
    return 0;
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
