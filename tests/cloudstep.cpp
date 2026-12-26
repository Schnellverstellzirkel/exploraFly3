#include "clouds.hpp"
#include <algorithm>
#include <bit>
#include <cstdio>
#include <exception>
#include <vector>

using namespace fly;

int main() try {
    Gpu gpu;
    gpu.open();
    Clouds c;
    c.create(gpu);
    constexpr VkExtent2D shape{256, 128};
    constexpr int n = int(shape.width * shape.height);
    Pass march;
    Image view;
    view.create(gpu, shape, VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    march.compute(gpu, "cloudstep.comp", {texture(c.body, gpu.repeat), output(view)}, sizeof(int));
    Buffer copy[2];
    for (auto &read : copy) {
        read.create(gpu, n * 8, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    }
    Frame f;
    f.create(gpu, 0);
    for (double cover : {.15, .4, .75, 1.}) {
        auto cmd = f.begin();
        c.fill(cmd, cover, &f);
        for (int mode : {0, 1}) {
            view.transition(cmd, storeOnly);
            march.bind(cmd, 0, &mode);
            vkCmdDispatch(cmd, shape.width / 8, shape.height / 8, 1);
            f.mark("trace");
            view.readback(cmd, copy[mode]);
            f.mark("copy");
        }
        f.submit();
        f.wait();
        int errors = 0;
        double count[2]{}, solid = 0.;
        auto val = [](Buffer &b, int i) {
            return double(std::bit_cast<_Float16>(static_cast<uint16_t *>(b.ptr)[i]));
        };
        for (int i = 0; i < n; ++i) {
            for (int j : {0, 2, 3}) {
                if (val(copy[0], 4 * i + j) != val(copy[1], 4 * i + j)) {
                    errors++;
                }
            }
            solid += val(copy[0], 4 * i + 2);
            for (int m : {0, 1}) {
                count[m] += val(copy[m], 4 * i + 1);
            }
        }
        auto t = f.report.ms;
        printf("cloud %.2f · setup %.3f (%.3f %.3f %.3f) · trace %.3f→%.3f ms · points %.2f→%.2f "
               "dense %.2f · errors %d\n",
               cover, t[0] + t[1] + t[2], t[0], t[1], t[2], t[3], t[5], count[0] / n, count[1] / n,
               solid / n, errors);
        if (errors || (cover <= .4 && count[1] > .6 * count[0])) {
            return 1;
        }
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
