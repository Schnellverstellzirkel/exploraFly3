#include "frames.hpp"
#include "shadow.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <cstdio>
#include <stdexcept>
#include <string_view>

using namespace fly;

namespace {
// The intended inclusive first row is ceil(-.5 - shear). In exact arithmetic
// [first,first+height) contains precisely one representative of every row.
// Endpoints suffice because the float comparison is monotone in row.
struct Stats {
    int columns{}, holes{}, repeats{}, clipped{}, integerClipped{};
};

void sweep(VkExtent2D dims, double degrees, bool fused, Stats &stats) {
    auto state = Sweep::forSun(dims, orientation(rad(degrees), rad(10)).forward);
    const int width = state.axis.x > 0 ? dims.height : dims.width;
    const int height = state.axis.x > 0 ? dims.width : dims.height;
    const int begin = -int(state.slopes.z);
    const int end = begin + state.lineCount(dims);
    for (int i = 0; i < width; ++i) {
        ++stats.columns;
        const double exact = double(state.axis.z) * i;
        const double shear = fused ? exact : double(float(exact));
        const int first = int(std::ceil(-.5 - shear));
        const int fixedFirst = -int(std::floor(float(shear + .5)));
        if (fixedFirst < begin || fixedFirst + height > end) {
            ++stats.integerClipped;
        }
        if (first < begin || first + height > end) {
            ++stats.clipped;
        }
        auto active = [&](int row) {
            const float b = float(double(row) + shear);
            return b >= -.5f && b < height - .5f && row >= begin && row < end;
        };
        // At production extents rounding changes at most one row at each end.
        const int count = height - 2 + active(first - 1) + active(first) +
                          active(first + height - 1) + active(first + height);
        if (count < height) {
            if (stats.holes == 0) {
                std::printf("first omitted texel in %ux%u, %s, heading %.2f, slope %.9g, "
                            "major step %d, first row %d, b=[%.9g,%.9g]\n",
                            dims.width, dims.height, fused ? "fused" : "split", degrees,
                            state.axis.z, i, first, float(first + shear),
                            float(first + height - 1 + shear));
            }
            stats.holes += height - count;
        }
        if (count > height) {
            stats.repeats += count - height;
        }
    }
}

void cpu() {
    for (auto dims : {VkExtent2D{1024, 760}, VkExtent2D{4096, 4096}, VkExtent2D{12288, 8192}}) {
        for (bool fused : {false, true}) {
            Stats stats;
            for (int i = 0; i < 360; ++i) {
                sweep(dims, double(i), fused, stats);
            }
            std::printf("%ux%u %s: %d columns, %d missing, %d duplicate, %d clipped, "
                        "%d integer intervals clipped\n",
                        dims.width, dims.height, fused ? "fused" : "split", stats.columns,
                        stats.holes, stats.repeats, stats.clipped, stats.integerClipped);
            if (stats.integerClipped) {
                throw std::runtime_error("Integer intervals exceed dispatched rows");
            }
        }
    }
}

// Render the same sun angle twice after two different known complete sweeps.
// The first pass of each pair fully initializes the image using an axis-aligned
// sun. History must not affect a fresh (non-cached) atlas.
int gpuTest(bool timing) {
    Gpu gpu;
    gpu.open();
    constexpr VkExtent2D dims{4096, 896};
    constexpr size_t texels = dims.width * dims.height;
    const std::vector<uint16_t> flat(texels, (128 + 100) * 16);
    Image heights;
    heights.upload(gpu, dims, VK_FORMAT_R16_UNORM, flat.data(), flat.size() * sizeof(uint16_t));
    Shadow shadow;
    shadow.create(gpu, heights);
    if (timing) {
        Frame frame;
        frame.create(gpu, 0);
        if (!frame.queries) {
            throw std::runtime_error("No timestamps");
        }
        std::array<double, 128> times;
        for (int i = -16; i < int(times.size()); ++i) {
            auto cmd = frame.begin();
            shadow.update(cmd, orientation(rad((i & 1) ? 1 : 0), rad(10)).forward);
            frame.mark("shadow");
            frame.submit();
            frame.wait();
            if (i >= 0) {
                times[i] = frame.report.total;
            }
        }
        std::sort(times.begin(), times.end());
        std::printf("128 GPU sweeps p50 %.4f, p95 %.4f, p99 %.4f, max %.4f ms\n", times[63],
                    times[121], times[126], times.back());
        return 0;
    }
    Buffer copy[2];
    for (int i = 0; i < 2; ++i) {
        copy[i].create(gpu, texels * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        auto cmd = gpu.begin();
        shadow.update(cmd, orientation(0, rad(i ? 65 : 35)).forward);
        shadow.update(cmd, orientation(rad(1), rad(10)).forward);
        shadow.field.readback(cmd, copy[i]);
        gpu.finish(cmd);
    }
    const auto *a = static_cast<const uint32_t *>(copy[0].ptr);
    const auto *b = static_cast<const uint32_t *>(copy[1].ptr);
    int changed = 0;
    for (size_t t = 0; t < texels; ++t) {
        if (a[t] != b[t]) {
            if (++changed <= 5) {
                std::printf("same sun, different prior sweep at (%zu,%zu), %08x vs %08x\n",
                            t % dims.width, t / dims.width, a[t], b[t]);
            }
        }
    }
    std::printf("%d of %zu texels retained a prior sweep\n", changed, texels);
    return changed ? 2 : 0;
}
} // namespace

int main(int argc, char **argv) try {
    if (argc == 1) {
        cpu();
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--gpu") {
        return gpuTest(false);
    }
    if (argc == 2 && std::string_view(argv[1]) == "--time") {
        return gpuTest(true);
    }
    throw std::invalid_argument("Expected --gpu, --time or no arguments");
} catch (const std::exception &error) {

    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
