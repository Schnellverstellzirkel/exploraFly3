#include "clouds.hpp"
#include "camera.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <exception>
#include <vector>

using namespace fly;

int main() try {
    Gpu gpu;
    gpu.open();
    Clouds c;
    c.create(gpu);
    constexpr VkExtent2D shape{384, 216};
    constexpr int n = int(shape.width * shape.height);
    Image view;
    view.create(gpu, shape, VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);

    struct Query {
        F4 sun, weather, probe;
        Lens lens;
    } params{};

    Pass check;
    check.compute(gpu, "cloudmotion.comp",
                  {texture(c.body, gpu.repeat), texture(c.source, gpu.linear), output(view),
                   texture(c.eddies, gpu.repeat)},
                  sizeof(Query));
    Buffer copy[2][2];
    for (auto &instant : copy) {
        for (auto &b : instant) {
            b.create(gpu, n * 8, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        }
    }
    Frame f;
    f.create(gpu, 0);
    int index = 0;
    for (double h : {50., 2013., 2750., 3800., 4800., 9000.}) {
        Camera camera;
        camera.verticalFov = rad(56.);
        camera.eye = {4627.174, -7488.68, h};
        camera.axes = orientation(rad(311.883),
                                  rad(h <= 50.     ? 15.
                                      : h >= 3500. ? -15.
                                                   : 1.),
                                  rad(16.));
        bool low = index == 1;
        V3 sun = orientation(rad(low ? 296. : 220.), rad(low ? 13. : 47.)).forward;
        params.sun = pack(sun);
        params.lens = camera.lens(16. / 9.);
        Weather w;
        if (low) {
            w.cover = .06;
        }
        auto cmd = f.begin();
        c.update(cmd, sun, w.cover);
        f.mark("lighting");
        // A 150 m/s aircraft at 180 Hz. The camera moves through one
        // periodic advection boundary on the final pair.
        if (index == 5) {
            w.offset.x = camera.eye.x + Clouds::period * .5 - .25 - w.wind.x * (index * 391.);
        }
        for (int i = 0; i < 2; ++i) {
            double dt = i / 180.;
            auto eye = camera.eye + camera.axes.forward * (150. * dt);
            params.weather = w.phase(eye, index * 391. + dt);
            for (int j = 0; j < 2; ++j) {
                params.probe =
                    j ? F4{float(eye.z), 24.f, .06f, 0.f} : F4{float(eye.z), 4.f, 0.f, 0.f};
                view.transition(cmd, storeOnly);
                check.bind(cmd, 0, &params);
                vkCmdDispatch(cmd, shape.width / 8, shape.height / 8, 1);
                f.mark("trace");
                view.readback(cmd, copy[i][j]);
                f.mark("copy");
            }
        }
        f.submit();
        f.wait();
        auto value = [&](int i, int j, int k) {
            return double(std::bit_cast<_Float16>(static_cast<uint16_t *>(copy[i][j].ptr)[k]));
        };
        std::vector<double> changes(n);
        double total = 0., mae = 0., motion = 0., beam = 0., source = 0.;
        for (int p = 0; p < n; p++) {
            auto delta = [&](int i, int k) {
                return value(i, 1, 4 * p + k) - value(i, 0, 4 * p + k);
            };
            total += value(0, 0, 4 * p + 2);
            source += value(0, 0, 4 * p);
            double diff = delta(0, 2);
            mae += std::abs(diff);
            beam += std::abs(delta(0, 0));
            changes[p] = std::abs(delta(1, 2) - diff);
            motion += changes[p];
        }
        std::sort(changes.begin(), changes.end());
        std::printf("Motion %5.0f m · normalized opacity %.5f beam %.5f · temporal MAE %.6f p99.9 "
                    "%.5f peak %.4f\n",
                    h, mae / total, beam / source, motion / n, changes[int(.999 * n)],
                    changes.back());
        if (!(total > 0. && source > 0. && mae / total < .008 && beam / source < .025 &&
              motion / n < .001 && changes[int(.999 * n)] < .02)) {
            return 1;
        }
        ++index;
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
