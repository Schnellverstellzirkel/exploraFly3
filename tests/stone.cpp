#include "material.hpp"
#include "pass.hpp"
#include <cstdio>
#include <cmath>
#include <exception>
using namespace fly;

int main() try {
    Gpu gpu;
    gpu.open();
    Image mat, result;
    loadMaterial(gpu, mat, "assets/rock.mat.zst");
    constexpr int n = 1024;
    result.create(gpu, {n, n}, VK_FORMAT_R8G8B8A8_UNORM,
                  VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    Pass pass;
    pass.compute(gpu, "stonecheck.comp", {texture(mat, gpu.repeat), output(result)});
    Buffer data;
    data.create(gpu, n * n * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto cmd = gpu.begin();
    result.transition(cmd, storeOnly);
    pass.bind(cmd, 0);
    vkCmdDispatch(cmd, n / 8, n / 8, 1);
    result.readback(cmd, data);
    gpu.finish(cmd);
    auto p = static_cast<uint8_t *>(data.ptr);
    double sd[4];
    for (int c = 0; c < 4; c++) {
        double x = 0, y = 0, xx = 0, yy = 0, xy = 0;
        int count = 0;
        for (int j = 0; j < n - 128; j++) {
            for (int i = 0; i < n - 128; i++) {
                for (int k : {128, n * 128}) {
                    int id = j * n + i;
                    double a = p[id * 4 + c], b = p[(id + k) * 4 + c];
                    x += a;
                    y += b;
                    xx += a * a;
                    xy += a * b;
                    yy += b * b;
                    count++;
                }
            }
        }
        double vx = xx - x * x / count, vy = yy - y * y / count;
        double corr = (xy - x * y / count) / std::sqrt(vx * vy);
        sd[c] = std::sqrt(vx / count);
        printf("channel %d · 1-period correlation %.5f, standard deviation %.4f\n", c, corr, sd[c]);
        if (!(sd[c] > 1) || (c % 2 ? std::abs(corr) > .15 : corr < .99)) {
            return 1;
        }
    }
    for (int k : {0, 2}) {
        if (std::abs(sd[k + 1] / sd[k] - 1) > .25) {
            return 2;
        }
    }
    return 0;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
