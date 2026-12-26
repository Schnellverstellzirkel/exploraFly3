#include "pass.hpp"
#include "space.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <cstdio>
#include <random>

using namespace fly;

namespace {
constexpr double earth = 6371000., depth = 2048.;

struct Ray {
    F4 probe, stable, basic;
};

double altitude(F4 p, double t) {
    double r2 = t * t * (1. - double(p.y) * p.y);
    return p.x + double(p.y) * t + r2 / (earth + std::sqrt(earth * earth - r2));
}

bool inside(F4 span, double t) {
    return (t >= span.x && t <= span.y) || (t >= span.z && t <= span.w);
}
} // namespace

int main() try {
    constexpr int n = 65536;
    Gpu gpu;
    gpu.open();
    Buffer samples;
    samples.create(gpu, sizeof(Ray) * n, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto rays = static_cast<Ray *>(samples.ptr);
    std::mt19937 rnd(616);
    auto draw = [&]() { return double(rnd()) / 4294967296.; };
    for (int i = 0; i < n; ++i) {
        double dz = 2. * draw() - 1., h = 20000. * draw() - 10000., limit = 65000.;
        switch (i % 8) {
        case 0:
            limit = draw() * 65000.;
            break;
        case 1:
            h = depth * draw();
            dz = .02 * (draw() - .5);
            break;
        case 2:
        case 3: {
            double d = draw() * 60000.;
            dz = -d / earth;
            h = earth * (1. / std::sqrt(1. - dz * dz) - 1.) + std::pow(draw(), 6.) * .002;
            if (i % 8 == 3) {
                h += depth;
            }
            break;
        }
        case 4:
            h = depth * (i & 8 ? 1. : 0.) + (draw() - .5) * .002;
            dz = (draw() - .5) * .0001;
            break;
        case 5:
            h = depth * (i & 8 ? 1. : 0.);
            dz = double((i / 8) % 3 - 1);
            break;
        case 6:
            h = -200. * draw();
            dz = .2 * draw();
            break;
        default:
            break;
        }
        rays[i].probe = {float(h), float(dz), float(limit), 0.f};
    }
    Pass test;
    test.compute(gpu, "cloudshell.comp", {storage(samples)});
    auto cmd = gpu.begin();
    test.bind(cmd, 0);
    vkCmdDispatch(cmd, n / 128, 1, 1);
    VkMemoryBarrier2 bar{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    bar.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    bar.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    bar.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    bar.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &bar;
    vkCmdPipelineBarrier2(cmd, &dep);
    gpu.finish(cmd);
    int bad[2]{}, pairs = 0;
    double peak[2]{};
    for (int i = 0; i < n; i++) {
        auto r = rays[i];
        if (r.stable.w > r.stable.z) {
            pairs++;
        }
        for (int mode = 0; mode < 2; mode++) {
            auto s = mode == 0 ? r.stable : r.basic;
            if (!(s.x >= 0. && s.x <= s.y && s.y <= s.z && s.z <= s.w && s.w <= r.probe.z)) {
                return 2;
            }
            for (float t : {s.x, s.y, s.z, s.w}) {
                if (t <= 0.f || t >= r.probe.z) {
                    continue;
                }
                double h = altitude(r.probe, t);
                peak[mode] = std::max(peak[mode], std::min(std::abs(h), std::abs(h - depth)));
            }
            for (int j = 0; j < 64; j++) {
                double t = (j + .5) * r.probe.z / 64.;
                double a = altitude(r.probe, t);
                if (std::min(std::abs(a), std::abs(a - depth)) < .01) {
                    continue;
                }
                bad[mode] += inside(s, t) != (a > 0. && a < depth);
            }
        }
    }
    printf("Cloud shell · %d tests, %d second segments · peak altitude error %.6g m vs %.6g m · %d "
           "vs %d wrong samples\n",
           n, pairs, peak[0], peak[1], bad[0], bad[1]);
    return bad[0] || peak[0] > .01 || pairs == 0;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
