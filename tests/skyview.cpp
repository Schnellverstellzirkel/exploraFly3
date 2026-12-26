#include "pass.hpp"
#include <cstdio>
#include <cmath>
#include <exception>
#include <vector>
#include <algorithm>
using namespace fly;

int main() try {
    Gpu gpu;
    gpu.open();
    constexpr int n = 512;
    Image outputMap;
    outputMap.create(gpu, {n, n}, VK_FORMAT_R8G8B8A8_UNORM,
                     VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    Buffer copy;
    copy.create(gpu, n * n * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    for (double slope : {0., .33, .75, 1.}) {
        Image bowl;
        std::vector<uint16_t> h(n * n);
        for (int j = 0; j < n; j++) {
            for (int i = 0; i < n; i++) {
                double d = std::hypot(i - n / 2, j - n / 2);
                h[j * n + i] = uint16_t(std::lround(16 * (129 + 10 * slope * std::max(0., d - 4))));
            }
        }
        bowl.upload(gpu, {n, n}, VK_FORMAT_R16_UNORM, h.data(), h.size() * 2);
        Pass pass;
        pass.compute(gpu, "relief.comp", {texture(bowl, gpu.linear), output(outputMap)});
        auto cmd = gpu.begin();
        outputMap.transition(cmd, storeOnly);
        pass.bind(cmd, 0);
        vkCmdDispatch(cmd, n / 8, n / 8, 1);
        outputMap.readback(cmd, copy);
        gpu.finish(cmd);
        auto p = static_cast<uint8_t *>(copy.ptr) + (n * n / 2 + n / 2) * 4;
        double sky = p[2] / 255.;
        printf("normal bytes %u %u ", p[0], p[1]);
        double expected = 1 / (1 + slope * slope);
        printf("Bowl grade %.2f · sky %.4f, infinite cone %.4f\n", slope, sky, expected);
        if (std::abs(sky - expected) > .022 || p[0] != 128 || p[1] != 128) {
            return 1;
        }
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
