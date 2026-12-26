#include "../research/plots/sampling.hpp"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

using namespace farm::reference;

int main(int argc, char **argv) try {
    auto path = argc > 1 ? argv[1] : "assets/olden.plots.v2.zst";
    auto map = read(path);
    auto &atlas = *map;
    std::ifstream input(path, std::ios::binary);
    std::vector<char> packed{std::istreambuf_iterator<char>(input), {}};
    auto damaged = [](std::span<const char> bytes) {
        try {
            decode(bytes);
        } catch (const std::runtime_error &) {
            return true;
        }
        return false;
    };
    if (packed.size() < 16 || !damaged({}) || !damaged({packed.data(), packed.size() / 2})) {
        return 1;
    }
    packed.back() ^= 1;
    if (!damaged(packed)) {
        return 2;
    }
    Quad reference{};
    int edges = 0, taps = 0;
    for (int mip = 0; mip < levels; ++mip) {
        int w = width >> mip, h = height >> mip, margin = gutter >> mip, offset = mipOffset(mip);
        Quad sums{};
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const auto &p = atlas.texels[offset + y * w + x];
                bool guarded = true;
                for (auto bounds : charts) {
                    int i = x - (bounds.offset >> mip);
                    if (i < margin || y < margin || i + margin >= (bounds.w >> mip) ||
                        y + margin >= (bounds.h >> mip)) {
                        continue;
                    }
                    guarded = false;
                    if ((x + 3 * y) % 17 == 0) {
                        double step = pitch << mip;
                        auto q = sample(atlas, bounds.x * pitch + (i + .5) * step,
                                        bounds.y * pitch + (y + .5) * step, step);
                        for (int c = 0; c < 4; ++c) {
                            if (std::abs(q[c] - p[c] * (c < 3 ? reflectanceRange : 1.) / 255.) >
                                1.e-10) {
                                return 3;
                            }
                        }
                        ++taps;
                    }
                }
                if (guarded) {
                    ++edges;
                    if (p != Pixel{}) {
                        throw std::runtime_error("Nonzero chart border");
                    }
                }
                for (int c = 0; c < 3; c++) {
                    if (p[c] > p[3]) {
                        return 4;
                    }
                }
                for (int c = 0; c < 4; c++) {
                    if (mip) {
                        // Quantization follows high-precision mip construction.
                        auto *child = &atlas.texels[mipOffset(mip - 1) + 4 * w * y + 2 * x];
                        int sum = child[0][c] + child[1][c] + child[2 * w][c] + child[2 * w + 1][c];
                        if (std::abs(4 * int(p[c]) - sum) > 4) {
                            return 5;
                        }
                    }
                    sums[c] += p[c];
                }
            }
        }
        for (double &sum : sums) {
            sum *= (pitch << mip) * (pitch << mip) / 255.;
        }
        if (!mip) {
            reference = sums;
        }
        printf("Mip %d area %.2f m² mean reflectance %.5f %.5f %.5f\n", mip, sums[3],
               reflectanceRange * sums[0] / sums[3], reflectanceRange * sums[1] / sums[3],
               reflectanceRange * sums[2] / sums[3]);
        if (sums[3] < 100000 || sums[3] > extent * extent) {
            return 6;
        }
        for (int c = 0; c < 4; c++) {
            if (std::abs(sums[c] / reference[c] - 1.) > .003) {
                return 7;
            }
        }
    }
    printf("%d texels checked, %d zero border texels, %d filtered centroids\n", texelCount, edges,
           taps);
    if (argc > 2) {
        using Clock = std::chrono::steady_clock;
        std::vector<double> samples;
        for (int i = 0; i < 101; ++i) {
            auto before = Clock::now();
            auto check = read(path);
            if (check->header != atlas.header) {
                return 8;
            }
            auto elapsed = std::chrono::duration<double, std::micro>(Clock::now() - before).count();
            if (i) {
                samples.push_back(elapsed);
            }
        }
        std::sort(samples.begin(), samples.end());
        printf("Read, decode and validate 100 trials, p50 %.1f p95 %.1f p99 %.1f µs\n", samples[49],
               samples[94], samples[98]);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
