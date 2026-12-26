#include "empennage.hpp"
#include "hinges.hpp"
#include "pass.hpp"
#include "rotation.hpp"
#include <cstdio>
#include <exception>

using namespace fly;
using namespace fly::wyvern;

namespace {
struct Pose {
    F4 point, normal;
};

struct Rigid {
    V3 pivot;
    Rotation rotation;
};

// Double precision reference for the shipped control mapping.
Rigid transform(int id, double input) {
    if (id == 14) {
        return {{0, rudder.y, rudder.start}, spin(unit({0, rudder.sweep, 1.}) * rad(28 * input))};
    }
    double side = id == 12 ? -1. : 1.;
    V3 axis = unit({1., side * elevator.sweep, side * elevator.rise});
    return {{side * elevator.start, elevator.y, elevator.z},
            spin(axis * rad(-input * (input > 0 ? 24 : 19)))};
}
} // namespace

int main() try {
    Builder b;
    b.empennage();
    std::vector<Vertex> source;
    auto collect = [&]() {
        for (auto v : b.vertices) {
            int id = int(v.param.z);
            if (id >= 12 && id <= 14) {
                source.push_back(v);
            }
        }
    };
    collect();
    auto begin = source.size();
    b.vertices.clear();
    b.indices.clear();
    empennage(b);
    collect();
    if (begin == 0 || begin == source.size()) {
        return 1;
    }
    constexpr uint32_t steps = 33;
    Gpu gpu;
    gpu.open();
    Buffer mesh, poses;
    auto count = uint32_t(source.size());
    mesh.create(gpu, sizeof(Vertex) * count, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    poses.create(gpu, steps * sizeof(Pose) * count, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    std::copy(source.begin(), source.end(), static_cast<Vertex *>(mesh.ptr));
    Pass pass;
    pass.compute(gpu, "empennage-motion.comp", {storage(mesh), storage(poses)}, 0);
    auto cmd = gpu.begin();
    pass.bind(cmd, 0, nullptr);
    vkCmdDispatch(cmd, (count + 63) / 64, steps, 1);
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
    auto values = static_cast<Pose *>(poses.ptr);
    double maxPos = 0, maxNormal = 0, hullGap = 10., rudderBottom = 10., tabTop = -10.;
    for (uint32_t j = 0; j < steps; ++j) {
        double t = 2. * j / (steps - 1.) - 1.;
        Rigid motions[] = {transform(12, t), transform(13, t), transform(14, t)};
        for (uint32_t i = 0; i < count; ++i) {
            auto &v = source[i];
            int id = int(v.param.z);
            auto &r = motions[id - 12];
            auto p = values[j * count + i].point.xyz();
            auto n = values[j * count + i].normal.xyz();
            double e = fly::length(p - r.pivot - r.rotation * (v.point.xyz() - r.pivot));
            double f = fly::length(n - r.rotation * v.normal.xyz());
            if (!std::isfinite(e + f)) {
                return 2;
            }
            maxPos = std::max(maxPos, e);
            maxNormal = std::max(maxNormal, f);
            if (i < begin) {
                continue;
            }
            if (id == 14) {
                rudderBottom = std::min(rudderBottom, p.z);
            } else {
                tabTop = std::max(tabTop, p.z);
                hullGap = std::min(hullGap, std::abs(p.x) - halfHull(p.y, p.z));
            }
        }
    }
    printf("%u GPU poses, %zu skin + %zu hardware vertices, max displacement error %.3f um, "
           "max normal error %.3g. Tab sample separation from hull %.3f m, rudder tab %.3f m.\n",
           steps, begin, source.size() - begin, maxPos * 1e6, maxNormal, hullGap,
           rudderBottom - tabTop);
    return maxPos < 3e-6 && maxNormal < 2e-6 && hullGap > .05 && rudderBottom > tabTop + .05 ? 0
                                                                                             : 3;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 4;
}
