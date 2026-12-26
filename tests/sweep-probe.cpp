#include "hinges.hpp"
#include "pass.hpp"
#include "rotation.hpp"
#include "sweep.hpp"
#include <cstdio>
#include <cstring>

using namespace fly;
using namespace fly::wyvern;

namespace {
struct Sample {
    F4 point, normal;
};

struct Pose {
    F4 controls, sweep;
};

struct Error {
    size_t count{};
    double square{}, worst{};

    void add(double d) {
        ++count;
        square += d * d;
        worst = std::max(worst, d);
    }

    void report(const char *label) const {
        printf("%s · %zu values · RMS %.7g · max %.7g\n", label, count, std::sqrt(square / count),
               worst);
    }
};

struct Body {
    V3 pin{};
    Rotation rotation{};

    V3 move(V3 p) const { return pin + rotation * (p - pin); }
};

Body bodyPose(int part, Pose input) {
    double sign = part == 10 || part == 15 || part == 17 ? -1. : 1.;
    if (part != 10 && part != 11 && (part < 15 || part > 18)) {
        return {};
    }
    auto h = part <= 11 ? aileron : part <= 16 ? brakeUpper : brakeLower;
    double roll = sign * input.controls.y;
    double angle = part <= 11
                       ? -roll * (roll > 0. ? 23. : 16.)
                       : input.controls.w * (part <= 16 ? brakeUpperDegrees : brakeLowerDegrees);
    V3 pin = {sign * h.start, h.y, h.z};
    return {pin, spin(unit({1., sign * h.sweep, sign * h.rise}) * rad(angle))};
}
} // namespace

int main() try {
    auto mesh = build();
    std::vector<Sample> samples;
    for (const auto &v : mesh.vertices) {
        auto p = v.point.xyz();
        if (std::abs(p.x) > 2.59 && p.y > -3.) {
            samples.push_back({pack(p, int(v.param.z)), v.normal});
        }
    }
    Gpu gpu;
    gpu.open();
    Buffer vertices;
    vertices.create(gpu, samples.size() * sizeof(Sample), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass probe;
    probe.compute(gpu, "sweep-probe.comp", {storage(vertices)}, sizeof(Pose));
    Error position, normal, rigidApprox;
    for (float brake : {0.f, .5f, 1.f}) {
        for (int i = 0; i <= 12; ++i) {
            Pose pose{{0, 2 * brake - 1, 0, brake}, {i / 12.f}};
            std::memcpy(vertices.ptr, samples.data(), samples.size() * sizeof(Sample));
            auto cmd = gpu.begin();
            probe.bind(cmd, 0, &pose);
            vkCmdDispatch(cmd, (samples.size() + 63) / 64, 1, 1);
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
            const auto *out = static_cast<const Sample *>(vertices.ptr);
            for (size_t k = 0; k < samples.size(); ++k) {
                auto source = samples[k];
                int id = int(source.point.w);
                auto rigid = bodyPose(id, pose);
                V3 p = rigid.move(source.point.xyz()), n = rigid.rotation * source.normal.xyz();
                auto point = [&](V3 x) { return sweptPoint(x, pose.sweep.x, id); };
                // Independently approximate two tangents, then recover the
                // normal of the displaced plane via their cross product.
                V3 tangent = unit(cross(n, std::abs(n.z) < .83 ? zenith : east)),
                   bitangent = cross(n, tangent);
                auto gradient = [&](V3 t) {
                    V3 d = t * 1.e-6;
                    return point(p + d) - point(p - d);
                };
                V3 target = unit(cross(gradient(tangent), gradient(bitangent)));
                V3 automatic = spin(zenith * sweptAngle(p, pose.sweep.x, id)) * n;
                position.add(fly::length(point(p) - out[k].point.xyz()) * 1.e6);
                if (std::abs(p.x) > sweepStart && std::abs(p.x) < sweepEnd) {
                    normal.add(fly::length(target - unit(out[k].normal.xyz())));
                    rigidApprox.add(fly::length(target - automatic));
                }
            }
        }
    }
    position.report("Position (micrometres)");
    rigidApprox.report("Rotated normals (unit chord)");
    normal.report("Actual normals (unit chord)");
    return position.worst < 2. && normal.worst < 1.e-5 && normal.count > 10000 ? 0 : 1;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
