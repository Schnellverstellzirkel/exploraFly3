#include "clouds.hpp"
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
    constexpr VkExtent2D shape{192, 96};
    constexpr int n = int(shape.width * shape.height);
    Image view;
    view.create(gpu, shape, VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    Pass trace;
    trace.compute(gpu, "cloudtrace.comp",
                  {texture(c.body, gpu.repeat), texture(c.source, gpu.linear), output(view),
                   texture(c.shade, gpu.repeat)},
                  5 * sizeof(F4));
    Buffer copy[4];
    for (auto &b : copy) {
        b.create(gpu, n * 8, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    }
    Frame f;
    f.create(gpu, 0);
    V3 sun = orientation(rad(220.), rad(47.)).forward;
    Weather weather;
    int pos = 0;
    for (double h : {-1700., 50., 1900., 2450., 3000., 3800., 4800., 9000.}) {
        auto cmd = f.begin();
        c.update(cmd, sun, .4);
        f.mark("lighting");
        F4 phase = weather.phase({1256., -1700., h}, pos * 862.);
        std::array<F4, 5> params{pack(sun), phase, F4{.9f, .8f, .7f, 0}, F4{.02f, .03f, .05f, 0}};
        int at = 0;
        for (auto stride : {F4{float(h), 0.f, 0.f, 0.f}, F4{float(h), 40.f, .128f, 0.f},
                            F4{float(h), 18.f, .05f, 0.f}, F4{float(h), 4.f, 0.f, 0.f}}) {
            params.back() = stride;
            int repeat = at == 0 ? 9 : 1;
            for (int i = 0; i < repeat; i++) {
                view.transition(cmd, storeOnly);
                trace.bind(cmd, 0, params.data());
                vkCmdDispatch(cmd, shape.width / 8, shape.height / 8, 1);
                f.mark("trace");
            }
            view.readback(cmd, copy[at++]);
            f.mark("copy");
        }
        f.submit();
        f.wait();
        auto cost = f.report.ms;
        std::sort(cost + 1, cost + 10);
        auto val = [&](int m, int i, int k) {
            return double(std::bit_cast<_Float16>(static_cast<uint16_t *>(copy[m].ptr)[4 * i + k]));
        };
        double count = 0., opacity = 0., emission = 0., alpha[2]{}, beam[2]{}, mist[2]{}, peak[2]{};
        for (int i = 0; i < n; i++) {
            for (int j = 0; j < 4; j++) {
                for (int k = 0; k < 4; k++) {
                    if (!(val(j, i, k) >= 0. && std::isfinite(val(j, i, k)))) {
                        return 1;
                    }
                }
            }
            for (int j = 1; j < 4; j++) {
                double a = val(j, i, 2), z = val(j, i, 3);
                if (a > 1.001 || z > 65000. * a + 50.) {
                    return 2;
                }
            }
            double a = val(3, i, 2), b = val(3, i, 0);
            count += a > 0.;
            opacity += a;
            emission += b;
            for (int j = 0; j < 2; j++) {
                double error = std::abs(a - val(j + 1, i, 2));
                alpha[j] += error;
                peak[j] = std::max(peak[j], error);
                beam[j] += std::abs(b - val(j + 1, i, 0));
                mist[j] += std::abs(val(3, i, 1) - val(j + 1, i, 1));
            }
        }
        printf("h %5.0f · %.4f ms · %5.1f%% cover · relative errors (probe/main) α %.3f/%.3f peak "
               "%.4f/%.4f B %.3f/%.3f S %.3f/%.3f\n",
               h, cost[5], 100. * opacity / n, alpha[0] / opacity, alpha[1] / opacity, peak[0],
               peak[1], beam[0] / emission, beam[1] / emission, mist[0] / opacity,
               mist[1] / opacity);
        if (count < 10. || alpha[1] / opacity > .025 || beam[1] / emission > .03) {
            return 3;
        }
        pos++;
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
