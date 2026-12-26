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
    constexpr int n = 512;
    Image map;
    map.create(gpu, {n, n}, VK_FORMAT_R16G16B16A16_SFLOAT,
               VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    Pass check;
    check.compute(gpu, "cloudshape.comp", {texture(c.eddies, gpu.repeat), output(map)},
                  2 * sizeof(float));
    Buffer copy;
    copy.create(gpu, n * n * 8, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Frame f;
    f.create(gpu, 0);
    for (double cover : {.06, .13, .22, .35, .4, .55, .72, .75, .9}) {
        auto params = Clouds::saturation(cover);
        auto cmd = f.begin();
        map.transition(cmd, storeOnly);
        check.bind(cmd, 0, params.data());
        vkCmdDispatch(cmd, n / 8, n / 8, 1);
        map.readback(cmd, copy);
        f.submit();
        f.wait();
        double total = 0., mass[2]{}, mae[2]{}, occup[2]{}, peak[2]{};
        auto value = [&](int i) {
            return double(std::bit_cast<_Float16>(static_cast<uint16_t *>(copy.ptr)[i]));
        };
        for (int i = 0; i < n * n * 4; i += 4) {
            double target = value(i);
            total += target;
            for (int j = 0; j < 2; j++) {
                double v = value(i + j + 1);
                mass[j] += v;
                double e = std::abs(v - target);
                mae[j] += e;
                peak[j] = std::max(peak[j], e);
                occup[j] += double((v > .001) != (target > .001));
            }
        }
        std::printf(
            "Shape %.2f · mass %.5f→%.5f · MAE %.5f→%.5f · occupancy %.5f→%.5f · peak %.4f→%.4f\n",
            cover, mass[0] / total, mass[1] / total, mae[0] / (n * n), mae[1] / (n * n),
            occup[0] / (n * n), occup[1] / (n * n), peak[0], peak[1]);
        if (!(total > 0. && std::abs(mass[1] / total - 1.) < .025 && mae[1] < mae[0] &&
              occup[1] < .5 * occup[0])) {
            return 1;
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
