#include "pass.hpp"
#include "rearview.hpp"
#include <cstdio>
#include <cstring>
#include <exception>

using namespace fly;
using namespace fly::wyvern;

struct Quality {
    double sum{}, worst{};
    int count{};

    void add(double pixels) {
        sum += pixels * pixels;
        worst = std::max(worst, pixels);
        ++count;
    }

    void show(const char *label) const {
        std::printf("%s · %d tests · RMS %.5f px · max %.5f px\n", label, count,
                    std::sqrt(sum / count), worst);
    }
};

int main() try {
    constexpr uint32_t limit = 64 * 1024;
    Gpu gpu;
    gpu.open();
    Buffer samples, state;
    samples.create(gpu, limit * sizeof(F4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto a = gpu.properties.limits.minUniformBufferOffsetAlignment;
    auto stride = ((sizeof(RearState) + a - 1) / a) * a;
    state.create(gpu, stride * framesInFlight, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    Pass probe;
    probe.compute(gpu, "rear-probe.comp", {storage(samples), slot(12, uniform(state, stride))});
    Quality linear, corrected;
    std::vector<V3> expected;
    for (double x : {-.095, 0., .095}) {
        for (double y : {-.09, 0., .025}) {
            for (double z : {-.065, 0., .065}) {
                V3 observer = eye + V3{x, y, z};
                auto camera = RearCamera::fit(observer);
                auto uniformState = RearState::camera(observer);
                std::memcpy(state.ptr, &uniformState, sizeof(uniformState));
                auto data = static_cast<F4 *>(samples.ptr);
                expected.clear();
                for (int j = -30; j <= 30; j++) {
                    for (int i = -64; i <= 64; i++) {
                        double u = i / 64., v = j / 30.;
                        if (u * u * u * u + v * v * v * v > 1.) {
                            continue;
                        }
                        auto [p, d] = RearCamera::ray(observer, u, v);
                        V3 uv = camera.project(d);
                        for (double depth : {.30, .65, 2.4, 6.6}) {
                            V3 point = p + d * depth;
                            V3 base = camera.project(point - camera.centre);
                            linear.add(std::hypot((uv.x - base.x) * 144., (uv.y - base.y) * 56.));
                            if (expected.size() >= limit) {
                                return 1;
                            }
                            data[expected.size()] = pack(point);
                            expected.push_back(uv);
                        }
                    }
                }
                std::fill(data + expected.size(), data + ((expected.size() + 63) / 64 * 64), F4{});
                auto cmd = gpu.begin();
                probe.bind(cmd, 0);
                vkCmdDispatch(cmd, (expected.size() + 63) / 64, 1, 1);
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
                for (size_t i = 0; i < expected.size(); i++) {
                    auto q = data[i];
                    auto target = expected[i];
                    if (!(std::abs(q.x) <= 1. && std::abs(q.y) <= 1. && q.z >= 0. && q.z <= 1. &&
                          q.w > 0.)) {
                        return 2;
                    }
                    corrected.add(std::hypot((target.x - q.x) * 144., (target.y - q.y) * 56.));
                }
            }
        }
    }
    linear.show("Linear centre");
    corrected.show("Actual shader");
    return corrected.worst < .001 ? 0 : 3;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 4;
}
