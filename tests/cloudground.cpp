#include "clouds.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <exception>
#include <string_view>

using namespace fly;

int main(int argc, char **argv) try {
    bool dump = argc == 2 && std::string_view(argv[1]) == "--dump";
    if (argc != 1 && !dump) {
        return 1;
    }
    Gpu gpu;
    gpu.open();
    Clouds c;
    c.create(gpu);
    constexpr int n = 128;
    constexpr int size = 384;
    Image samples;
    samples.create(gpu, {n, n}, VK_FORMAT_R16G16B16A16_SFLOAT,
                   VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    Pass probe;
    probe.compute(gpu, "cloudground.comp", {texture(c.shade, gpu.repeat), output(samples)},
                  2 * sizeof(F4));
    Buffer base, results[4];
    constexpr uint32_t baseBytes = size * size * 4;
    constexpr uint32_t sampleBytes = n * n * 8;
    if (dump) {
        base.create(gpu, baseBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    }
    for (auto &b : results) {
        b.create(gpu, sampleBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    }
    Frame f;
    f.create(gpu, 0);
    double maxError = 0.;
    int count = 0;
    for (double deg : {90., 49., 25., 13., 7., 3.}) {
        V3 sun = orientation(rad(245.), rad(deg)).forward;
        auto cmd = f.begin();
        c.update(cmd, sun, .4);
        for (int i = 0; i < 4; i++) {
            float height = 500.f + 1000.f * i;
            std::array<F4, 2> params{pack(sun), F4{0, 0, height, .4f}};
            samples.transition(cmd, storeOnly);
            probe.bind(cmd, 0, params.data());
            vkCmdDispatch(cmd, n / 8, n / 8, 1);
            samples.readback(cmd, results[i]);
        }
        if (dump) {
            c.shade.readback(cmd, base, 1);
            c.shade.transition(cmd, sampled);
        }
        f.submit();
        f.wait();
        if (dump && std::fwrite(base.ptr, 1, baseBytes, stdout) != baseBytes) {
            return 2;
        }
        for (auto &b : results) {
            if (dump && std::fwrite(b.ptr, 1, sampleBytes, stdout) != sampleBytes) {
                return 2;
            }
            auto at = [&](int j) {
                return double(std::bit_cast<_Float16>(static_cast<uint16_t *>(b.ptr)[j]));
            };
            for (int j = 0; j < n * n * 4; j += 4) {
                double up = at(j), sky = at(j + 1), returned = at(j + 2), reflected = at(j + 3);
                if (!std::isfinite(up + sky + returned + reflected) || up < 0. || sky < 0. ||
                    returned < 0. || reflected < 0. || up > .44 || sky > .181 || returned > up ||
                    reflected > sky) {
                    return 3;
                }
                // The effective hemispherical transmittance for sky
                // input follows by inverting the Lambertian series.
                double t = (1. - .18) * sky / (.18 * (1. - sky));
                maxError = std::max({maxError, std::abs((1. - t) * up - returned),
                                     std::abs((1. - t) * sky - reflected)});
                ++count;
            }
        }
    }
    std::fprintf(stderr, "Ground feedback %d samples · maximum balance error %.6g\n", count,
                 maxError);
    return maxError > .001;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
