#include "pass.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
using namespace fly;

int main() try {
    constexpr int n = 65536;
    Gpu gpu;
    gpu.open();
    Buffer result;
    result.create(gpu, n * sizeof(float), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass probe;
    probe.compute(gpu, "sightscheck.comp", {storage(result)});
    auto cmd = gpu.begin();
    probe.bind(cmd, 0);
    vkCmdDispatch(cmd, n / 64, 1, 1);
    VkMemoryBarrier2 bar{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    bar.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    bar.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    bar.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    bar.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &bar;
    vkCmdPipelineBarrier2(cmd, &dep);
    gpu.finish(cmd);
    const auto data = static_cast<const float *>(result.ptr);
    double error = 0, scalarError = 0;
    for (int i = 0; i < n; ++i) {
        constexpr double index = 1.5168;
        const double a = double(i) / (n - 1);
        const double b = std::cos(std::asin(std::sqrt(1 - a * a) / index));
        auto power = [](double x, double y) {
            double r = (x - y) / (x + y);
            return r * r;
        };
        auto plate = [](double r) { return r == 1 ? 1 : r + (1 - r) * (1 - r) * r / (1 - r * r); };
        double s = power(a, index * b), p = power(b, index * a);
        double ref = .5 * (plate(s) + plate(p));
        scalarError = std::max(scalarError, std::abs(ref - plate(.5 * (s + p))));
        if (!(data[i] >= 0 && data[i] <= 1)) {
            return 1;
        }
        error = std::max(error, std::abs(ref - data[i]));
    }
    printf("Sight plate · %d samples · normal %.6f · 45 deg %.6f · grazing %.6f · "
           "max abs GPU error %.3g · scalar approximation %.3g\n",
           n, data[n - 1], data[std::lround((n - 1) / std::sqrt(2.))], data[0], error, scalarError);
    return error < 1.e-6 ? 0 : 1;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
