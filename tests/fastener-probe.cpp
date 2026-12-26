#include "pass.hpp"
#include "space.hpp"
#include <cstdio>
#include <cstring>
#include <vector>
using namespace fly;

struct Metric {
    double sum{}, max{};
    int count{};

    void add(double d) {
        sum += d * d;
        max = std::max(max, std::abs(d));
        ++count;
    }

    void print(const char *label) const {
        printf("%s · %d tests · RMS %.7g · max %.7g\n", label, count, std::sqrt(sum / count), max);
    }
};

// Exact primitive in one quadrant, extended to all four by reflection.
double area(double x, double y) {
    double a = std::min(std::abs(x), 1.), b = std::min(std::abs(y), 1.);
    auto primitive = [](double t) { return .5 * (t * std::sqrt(1. - t * t) + std::asin(t)); };
    double x0 = std::min(a, std::sqrt(1. - b * b));
    return std::copysign(x0 * b + primitive(a) - primitive(x0), x * y);
}

double exact(V3 p, double w, double h) {
    double x = p.y / .004, y = p.z / .004;
    return (area(x + .5 * w, y + .5 * h) - area(x + .5 * w, y - .5 * h) -
            area(x - .5 * w, y + .5 * h) + area(x - .5 * w, y - .5 * h)) /
           (w * h);
}

int main() try {
    Gpu gpu;
    gpu.open();
    Buffer vertices;
    vertices.create(gpu, 64 * 64 * 81 * sizeof(F4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass probe;
    probe.compute(gpu, "fastener-probe.comp", {storage(vertices)});
    auto cmd = gpu.begin();
    probe.bind(cmd, 0);
    vkCmdDispatch(cmd, 8, 8, 81);
    VkMemoryBarrier2 memory{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    memory.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    memory.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    memory.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    memory.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo info{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    info.memoryBarrierCount = 1;
    info.pMemoryBarriers = &memory;
    vkCmdPipelineBarrier2(cmd, &info);
    gpu.finish(cmd);
    const auto *out = static_cast<const F4 *>(vertices.ptr);
    Metric current, prior, deltaNew, deltaOld, massOld, massNew;
    for (int k = 0; k < 81; ++k) {
        double w = std::ldexp(1., k % 9 - 4);
        double h = std::ldexp(1., k / 9 - 4);
        double measured = 0, previous = 0, target = 0;
        for (int j = 0; j < 64; ++j) {
            double pa = 0, pb = 0, pe = 0;
            for (int i = 0; i < 64; ++i) {
                auto p = out[i + 64 * (j + 64 * k)];
                double ideal = exact({0., p.z, p.w}, w, h);
                current.add(p.x - ideal);
                prior.add(p.y - ideal);
                measured += p.x;
                previous += p.y;
                target += ideal;
                if (i > 0 && w > (2.5 + w) / 64.) {
                    deltaNew.add(p.x - pa - ideal + pe);
                    deltaOld.add(p.y - pb - ideal + pe);
                }
                pa = p.x;
                pb = p.y;
                pe = ideal;
            }
        }
        massNew.add(measured / target - 1.);
        massOld.add(previous / target - 1.);
    }
    prior.print("Prior coverage");
    current.print("Integrated coverage");
    deltaOld.print("Prior step");
    deltaNew.print("Integrated step");
    massOld.print("Prior area ratio error");
    massNew.print("Integrated area ratio error");
    return current.max < .0015 && massNew.max < .002 && current.sum < .001 * prior.sum ? 0 : 1;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
