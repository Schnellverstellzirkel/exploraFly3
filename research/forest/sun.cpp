#include "renderer.hpp"
#include "scene.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>

using namespace fly;

int main() try {
    Terrain field;
    const char *data = "assets/olden.efh";
    field.load({&data, 1}, 1);
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, {960, 600});
    auto &pass = renderer.understorey;
    constexpr int n = Understorey::lightSide;
    Buffer read;
    read.create(gpu, n * n * sizeof(uint16_t), VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Scene scene;
    scene.wind.speed = 0.;
    scene.temporal = false;
    scene.light.sun = orientation(rad(238), rad(40)).forward;
    V3 axis = unit(pack(scene.light.sun).xyz()), x = unit(cross(zenith, axis)), y = cross(axis, x);
    unsigned frame = 0;
    for (int site = 0; site < 2; site++) {
        Point anchor = site ? Point{5397.719, 2890.031, 179.1} : Point{3979.094, 1423.844, 3.54};
        auto centre = anchor + V3{0., 0., .22};
        std::vector<uint16_t> depth(n * n);
        auto quantized = [](V3 basis, Point p) {
            return int(std::round(dot(basis, p - Point{}) * (n / 16.)));
        };
        uint64_t occupied = 0, changed = 0, total = 0;
        double depthError = 0.;
        auto origin = centre + V3{.41, .7, .57};
        // Move the eye by 0.95 m, yaw a full turn and alternate fields of view.
        for (int i = 0; i < 32; ++i) {
            auto eye = origin + V3{.01253 * i, -.02341 * i, .01481 * i};
            auto yaw = (site ? 150. : 262.) + i * 11.25;
            scene.camera = {eye, orientation(rad(yaw), rad(-17.)), rad(i % 3 == 0 ? 31. : 49.)};
            frame ^= 1;
            auto cmd = gpu.begin();
            renderer.record(cmd, frame, field, scene);
            pass.direct.readback(cmd, read);
            gpu.finish(cmd);
            const auto *now = static_cast<uint16_t *>(read.ptr);
            if (!i) {
                std::copy_n(now, n * n, depth.data());
                continue;
            }
            int dx = quantized(x, origin) - quantized(x, eye);
            int dy = quantized(y, origin) - quantized(y, eye);
            double delta = dot(origin - eye, axis) * (65535. / 48.);
            // The sun points up the bank. Projected ground in the roadside
            // test lies about 1.6 m below the optical axis.
            int vertical = n / 2 - (site ? 0 : 154);
            for (int j = vertical - 72; j < vertical + 72; ++j) {
                for (int k = n / 2 - 72; k < n / 2 + 72; ++k) {
                    int a = depth[n * j + k];
                    int b = now[n * (j + dy) + k + dx];
                    ++total;
                    if (!a && !b) {
                        continue;
                    }
                    ++occupied;
                    if (a && b && std::abs(a + delta - b) <= 2.) {
                        depthError = std::max(depthError, std::abs(a + delta - b));
                    } else {
                        ++changed;
                    }
                }
            }
        }
        printf("site %i compared %llu samples, %llu occupied, %llu changed (%.4f%%), stable "
               "residual %.4f quantization units\n",
               site, (unsigned long long)total, (unsigned long long)occupied,
               (unsigned long long)changed, changed * 100. / std::max<uint64_t>(1, occupied),
               depthError);
        if (occupied < 3000 || changed * 1000 > occupied * 2) {
            throw std::runtime_error("Light-space contact changed with view");
        }
    }
    return 0;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
