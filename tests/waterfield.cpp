#include "waterfield.hpp"
#include <cstdio>
#include <exception>
#include <string_view>
#include <vector>

using namespace fly;
using namespace fly::water;

namespace {
constexpr int tile = 256;

struct Survey {
    double distance, slope, level;
};

Survey bank(double x, double y) {
    int i = int(x) / tile, j = int(y) / tile;
    double angle = pi * (i + 4 * j) / 16.;
    double distance =
        10. * ((x - (i + .5) * tile) * std::cos(angle) + (y - (j + .5) * tile) * std::sin(angle));
    return {distance, .047 * double(1 << j), i % 2 == 0 ? 0. : 735.};
}
} // namespace

int main(int argc, char **argv) try {
    bool probe = argc == 2 && std::string_view(argv[1]) == "--probe";
    if (argc != 1 && !probe) {
        return 2;
    }
    // The smoke test exercises both sides of the shoreline in exactly
    // one workgroup, including the distance refinement and wind loops.
    uint32_t side = probe ? 32u : 4u * tile;
    int size = int(side);
    auto survey = [=](double x, double y) {
        return probe ? Survey{10. * (x - 16.), .18, 0.} : bank(x, y);
    };
    Gpu gpu;
    gpu.open();
    std::vector<uint16_t> h(size * size);
    std::vector<uint8_t> mask(size * size);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            auto [d, s, z] = survey(x + .5, y + .5);
            // Simulate elevation data clipped at the upper lake level or
            // on a constant sea shelf. Both hide the real bottom from the GPU.
            double elevation = z + std::max(-s * d, z > 0. ? 0. : -2.5);
            h[y * size + x] = uint16_t(std::lround(16 * (128 + elevation)));
            mask[y * size + x] = d >= 0 && z > 0 ? 255 : 0;
        }
    }
    Image heights, lakes;
    heights.upload(gpu, {side, side}, VK_FORMAT_R16_UNORM, h.data(), 2 * h.size());
    lakes.upload(gpu, {side, side}, VK_FORMAT_R8_UNORM, mask.data(), mask.size());
    Basins basin;
    basin.create(gpu, heights, lakes);
    Buffer copy;
    int n = size / Basins::step;
    copy.create(gpu, n * n * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto cmd = gpu.begin();
    basin.coast.readback(cmd, copy);
    gpu.finish(cmd);
    auto p = static_cast<uint8_t *>(copy.ptr);
    std::vector<double> distanceError, relativeError;
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++, p += 4) {
            double u = (x + .5) * Basins::step, v = (y + .5) * Basins::step;
            if (!probe && (std::abs(std::fmod(u, tile) - .5 * tile) > 36 ||
                           std::abs(std::fmod(v, tile) - .5 * tile) > 36)) {
                continue;
            }
            auto [d, s, z] = survey(u, v);
            if (d < -50. || d > 270.) {
                continue;
            }
            double distance = 576. * p[0] * p[0] / (255. * 255.) - 64.;
            double slope = p[1] * p[1] / (255. * 255.);
            distanceError.push_back(std::abs(distance - d));
            if (d >= 60.) {
                relativeError.push_back(std::abs((distance * slope) / (d * s) - 1.));
            }
            if (p[2] < 80 || (d < -15. && p[3] > 0) || (d > 15. && p[3] == 0)) {
                return 1;
            }
        }
    }
    auto stats = [](const char *name, std::vector<double> &samples) {
        std::sort(samples.begin(), samples.end());
        auto count = samples.size();
        double p95 = samples[count * 95 / 100];
        std::printf("Water %s n=%zu absolute error p50 %.4f, p95 %.4f, peak %.4f\n", name, count,
                    samples[count / 2], p95, samples.back());
        return p95;
    };
    double distance = stats("shore (m)", distanceError);
    double depth = stats("depth (fraction)", relativeError);
    return distance < 6. && depth < .15 ? 0 : 2;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 3;
}
