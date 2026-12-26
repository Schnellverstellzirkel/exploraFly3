#include "frames.hpp"
#include "lakes.hpp"
#include "waterfield.hpp"
#include "wateroptics.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

using namespace fly;
using namespace fly::water;

namespace {
struct Summary {
    double sum = 0., absolute = 0., squared = 0.;
    std::vector<double> errors;

    void add(double residual) {
        sum += residual;
        absolute += std::abs(residual);
        squared += residual * residual;
        errors.push_back(std::abs(residual));
    }

    void report(const char *label) {
        if (errors.empty()) {
            return;
        }
        std::sort(errors.begin(), errors.end());
        auto n = errors.size();
        std::printf("%-20s n=%7zu bias %+8.4f MAE %.4f RMS %.4f p50 %.4f p95 %.4f p99 %.4f\n",
                    label, n, sum / n, absolute / n, std::sqrt(squared / n), errors[n / 2],
                    errors[95 * n / 100], errors[99 * n / 100]);
    }
};

constexpr int n = gridSide / Basins::step;

void evaluate(const uint8_t *field, const Heights &source, double level) {
    // Quantify the error made by hiding dry terrain under a synthetic
    // horizontal lake. Stay inside the original survey's unmorphed area.
    Summary error[5], bottom, baseline;
    size_t i = 0;
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++, i += 4) {
            double u = (x + .5) * Basins::step, v = (y + .5) * Basins::step;
            if (std::hypot(u - gridSide * .5, v - gridSide * .5) * gridStep >= 10500.) {
                continue;
            }
            int k = int(u - .5) + gridSide * int(v - .5);
            double z = .25 * (altitude(source[k]) + altitude(source[k + 1]) +
                              altitude(source[k + gridSide]) + altitude(source[k + gridSide + 1]));
            double depth = level - z;
            if (depth <= 0. || depth > 50.) {
                continue;
            }
            double shore = std::max(0., 576. * field[i] * field[i] / (255. * 255.) - 64.);
            double slope = field[i + 1] * field[i + 1] / (255. * 255.);
            double estimate = shore * slope;
            int bin = depth < 2. ? 0 : depth < 5. ? 1 : depth < 10. ? 2 : depth < 20. ? 3 : 4;
            error[bin].add(estimate - depth);
            bottom.add(std::exp(-estimate / 5.) - std::exp(-depth / 5.));
            baseline.add(std::exp(-shore * .15 / 5.) - std::exp(-depth / 5.));
        }
    }
    for (int k = 0; k < 5; k++) {
        error[k].report(std::array{"depth < 2m", "depth 2-5m", "depth 5-10m", "depth 10-20m",
                                   "depth 20-50m"}[k]);
    }
    bottom.report("bottom transmittance");
    baseline.report("constant slope .15");
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 2 || argc > 5) {
        std::fprintf(stderr, "usage: waterfieldaudit ATLAS [FLOOD_M=0] [PASSES=0] [FIELD.bin]\n");
        return 2;
    }
    double level = argc > 2 ? std::atof(argv[2]) : 0.;
    int repeats = argc > 3 ? std::atoi(argv[3]) : 0;
    if (repeats < 0 || repeats > 256 || level < 0. || level > 3000.) {
        return 2;
    }
    Terrain map;
    map.load({&argv[1], 1}, 1);
    Heights original;
    Lakes lakes;
    if (level > 0.) {
        original = map.values;
        lakes.water.resize(gridArea);
        for (int i = 0; i < gridArea; i++) {
            if (altitude(original[i]) <= level) {
                lakes.water[i] = 255;
                map.values[i] = uint16_t(std::lround(16 * (level + 128)));
            }
        }
    } else {
        lakes.find(map);
    }
    Gpu gpu;
    gpu.open();
    Image heights, mask;
    heights.upload(gpu, {gridSide, gridSide}, VK_FORMAT_R16_UNORM, map.values.data(), 2 * gridArea);
    mask.upload(gpu, {gridSide, gridSide}, VK_FORMAT_R8_UNORM, lakes.water.data(), gridArea);
    Basins basin;
    basin.create(gpu, heights, mask);
    if (repeats) {
        Summary ms, startup;
        Pass compute;
        compute.compute(
            gpu, "waterfield.comp",
            {texture(heights, gpu.linear), texture(mask, gpu.linear), output(basin.coast)},
            sizeof(F4));
        Frame frame;
        frame.create(gpu, 0);
        Breeze wind;
        F4 p{float(wind.direction.x), float(wind.direction.y), float(wind.speed),
             float(wind.fetch)};
        for (int i = -4; i < repeats; i++) {
            auto cmd = frame.begin();
            basin.coast.transition(cmd, storeOnly);
            compute.bind(cmd, frame.index, &p);
            vkCmdDispatch(cmd, n / 8, n / 8, 1);
            basin.coast.transition(cmd, sampled);
            frame.mark("coast");
            frame.submit();
            frame.wait();
            if (i >= 0) {
                ms.add(frame.report.total);
            }
        }
        ms.report("field GPU ms");
        for (int i = 0; i < repeats; i++) {
            OpticsTable table;
            auto t = std::chrono::steady_clock::now();
            table.build();
            startup.add(
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t)
                    .count());
        }
        startup.report("optics CPU ms");
    }
    Buffer copy;
    copy.create(gpu, n * n * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto cmd = gpu.begin();
    basin.coast.readback(cmd, copy);
    gpu.finish(cmd);
    if (level > 0.) {
        evaluate(static_cast<const uint8_t *>(copy.ptr), original, level);
    }
    if (argc > 4) {
        FILE *file = std::fopen(argv[4], "wb");
        if (!file) {
            throw std::runtime_error("field output open failed");
        }
        size_t wrote = std::fwrite(copy.ptr, 4, n * n, file);
        if (std::fclose(file) || wrote != n * n) {
            throw std::runtime_error("field output failed");
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
