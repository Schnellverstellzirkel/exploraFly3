#include "shadow.hpp"
#include <cstdio>
#include <stdexcept>
#include <bit>
using namespace fly;

int main() try {
    Gpu gpu;
    gpu.open();
    constexpr int w = 1024, h = 760;
    std::vector<uint16_t> z(w * h);
    auto surface = [](int x, int y) {
        // Include submerged terrain. Water receives at zero even where the
        // terrain casting the shadow lies below the water surface.
        return -32 + 320. * std::exp(-std::pow((x - 470.) / 38, 2)) +
               150. * std::exp(-std::pow((y - 195.) / 20, 2));
    };
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            z[j * w + i] = uint16_t(std::lround((128 + surface(i, j)) * 16));
        }
    }
    Image terrain;
    terrain.upload(gpu, {w, h}, VK_FORMAT_R16_UNORM, z.data(), 2 * z.size());
    Shadow shadow;
    shadow.create(gpu, terrain);
    Buffer copy;
    copy.create(gpu, 4 * z.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    int n = 0;
    double maxCentre = 0, maxRadius = 0, maxGround = 0;
    for (double deg : {0., 90., 180., 270., 45., 67., -24., -110., 142.}) {
        auto cmd = gpu.begin();
        V3 sun = orientation(rad(deg), rad(10.)).forward;
        if (!shadow.update(cmd, sun) || shadow.update(cmd, sun)) {
            return 2;
        }
        auto &setup = shadow.sweep;
        auto ax = setup.axis;
        shadow.field.readback(cmd, copy);
        gpu.finish(cmd);
        auto data = static_cast<uint32_t *>(copy.ptr);
        int M = ax.x > 0 ? h : w, N = ax.x > 0 ? w : h;
        for (int r = 0; r < setup.lineCount({w, h}); r += 3) {
            int row = r - int(setup.slopes.z);
            double upper = -4096, lower = -4096;
            for (int i = 0; i < M; i++) {
                int a = int(ax.w) + i * int(ax.y);
                double b = float(row) + float(i) * ax.z;
                int shifted = row + int(std::floor(float(i) * ax.z + .5f));
                if (shifted < 0 || shifted >= N) {
                    continue;
                }
                auto get = [&](int m) {
                    int j = std::clamp(m, 0, N - 1);
                    return altitude(z[ax.x > 0 ? a * w + j : j * w + a]);
                };
                int b0 = int(std::floor(b));
                double height = std::lerp(get(b0), get(b0 + 1), b - b0);
                int y = (row + 32 * N) % N;
                int index = ax.x > 0 ? a * w + y : y * w + a;
                uint32_t q = data[index];
                if (!std::isnormal(std::bit_cast<float>(q))) {
                    return 3;
                }
                double c = q & 32767u;
                double mid = c == 0 ? -4096. : std::min(c * .125 - 128., c * 4. - 2112.);
                constexpr uint32_t stride = (15u * (1u << 23) + 63u) / 127u;
                double radius = std::bit_cast<float>(std::bit_cast<uint32_t>(.125f) +
                                                     ((q >> 15) & 127u) * stride);
                uint32_t mag = ((q >> 22) & 511u) - 2u;
                double d = std::bit_cast<float>((124u << 23) + (mag << 18)) - .125;
                d = q >> 31 ? -d : d;
                double refMid = .5 * (lower + upper);
                double refRadius = std::max(.125, .5 * (lower - upper));
                maxCentre = std::max(maxCentre, std::abs(mid - refMid));
                maxRadius =
                    std::max(maxRadius, std::abs(radius - refRadius) / std::max(1., refRadius));
                double refGround = std::max(0., height) - refMid;
                maxGround = std::max(maxGround,
                                     std::abs(d - refGround) / std::max(1., std::abs(refGround)));
                upper = std::max(height, upper) - setup.slopes.x;
                lower = std::max(height, lower) - setup.slopes.y;
                n++;
            }
        }
    }
    printf("Sweeps · %d triples · peak centre %.4f m, radius %.4f, ground %.4f\n", n, maxCentre,
           maxRadius, maxGround);
    // Radius and ground errors are relative to at least one metre.
    return maxCentre < .25 && maxRadius < .12 && maxGround < .2 ? 0 : 1;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
