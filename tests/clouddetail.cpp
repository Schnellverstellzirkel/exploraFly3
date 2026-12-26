#include "clouds.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <exception>

using namespace fly;

int main() try {
    Gpu gpu;
    gpu.open();
    Clouds c;
    c.create(gpu);
    constexpr int n = 128;
    Image map;
    map.create(gpu, {n, n}, VK_FORMAT_R16G16B16A16_SFLOAT,
               VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    Pass check;
    check.compute(gpu, "clouddetail.comp",
                  {texture(c.body, gpu.repeat), texture(c.eddies, gpu.repeat),
                   texture(c.shade, gpu.repeat), output(map)},
                  sizeof(F4));
    Buffer copy;
    copy.create(gpu, n * n * 8, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Frame f;
    f.create(gpu, 0);
    for (double deg : {90., 49., 25., 13.}) {
        V3 sun = orientation(rad(245.), rad(deg)).forward;
        auto params = pack(sun);
        auto cmd = f.begin();
        c.update(cmd, sun, .4);
        map.transition(cmd, storeOnly);
        check.bind(cmd, 0, &params);
        vkCmdDispatch(cmd, n / 8, n / 8, 1);
        map.readback(cmd, copy);
        f.submit();
        f.wait();
        double total = 0., fine = 0., mae = 0., base = 0., bias = 0., seam = 0.;
        auto value = [&](int i) {
            return double(std::bit_cast<_Float16>(static_cast<uint16_t *>(copy.ptr)[i]));
        };
        for (int i = 0; i < n * n * 4; i += 4) {
            double t = value(i), s = value(i + 1), light = value(i + 2);
            if (!(t >= 0. && s >= 0. && std::isfinite(t + s + light + value(i + 3)))) {
                return 1;
            }
            total += t;
            fine += s;
            base += std::abs(std::exp(-t) - light);
            mae += std::abs(std::exp(-s) - light);
            bias += std::exp(-s) - light;
            seam = std::max(seam, value(i + 3));
        }
        std::printf("Detail %.0f° · mass %.5f · shadow MAE coarse %.5f and fine %.5f · bias %.5f · "
                    "seam %.5f\n",
                    deg, fine / total, base / (n * n), mae / (n * n), bias / (n * n), seam);
        if (!(total > 0. && std::abs(fine / total - 1.) < .01 && std::abs(bias) / (n * n) < .012 &&
              mae / (n * n) < .03 && seam < .01)) {
            return 2;
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
