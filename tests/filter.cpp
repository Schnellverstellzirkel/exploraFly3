#include "waves.hpp"
#include <bit>
#include <cstdio>
#include <exception>
using namespace fly;
using namespace fly::water;

int main() try {
    Gpu gpu;
    gpu.open();
    Spectrum sea;
    sea.build({});
    Waves waves;
    waves.create(gpu, sea);
    Filters filters;
    filters.create(gpu, waves.surface);
    Buffer copy;
    copy.create(gpu, 8 * Filters::layers * plane, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto cmd = gpu.begin();
    waves.transform(cmd, 9.3);
    filters.update(cmd);
    gpu.finish(cmd);
    double expected[bands]{};
    double err = 0, negative = 0, remaining = 0;
    for (int l = 0; l < Filters::levels; l++) {
        auto read = gpu.begin();
        filters.map.readback(read, copy, l);
        gpu.finish(read);
        auto p = static_cast<uint16_t *>(copy.ptr);
        auto value = [&]() { return double(std::bit_cast<_Float16>(*p++)); };
        int size = (N >> l) * (N >> l);
        for (int b = 0; b < bands; b++) {
            double h = 0, ms = 0, filtered = 0;
            for (int i = 0; i < size; i++) {
                double height = value(), x = value(), y = value(), sigma = value();
                if (!std::isfinite(height + x + y + sigma)) {
                    return 1;
                }
                h += height;
                ms += sigma;
                filtered += x * x + y * y;
                negative = std::min(negative, sigma - x * x - y * y);
            }
            if (std::abs(h / size) > 1e-5) {
                return 2;
            }
            if (l == 0) {
                expected[b] = ms;
            }
            err = std::max(err, std::abs((ms / size) / (expected[b] / plane) - 1));
            if (l == Filters::levels - 1) {
                remaining += filtered / ms / bands;
            }
        }
    }
    printf("Waves · slope energy drift %.6f%% · negative roundoff %.6g · resolved at coarsest "
           "%.2f%%\n",
           100 * err, negative, remaining * 100);
    return err < .001 && negative > -.001 && remaining < .4 ? 0 : 3;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
