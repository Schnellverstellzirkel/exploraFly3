#include "loft.hpp"
#include "pass.hpp"
#include "portrait.hpp"
#include "seated.hpp"
#include <cstdio>
#include <exception>
#include <stdexcept>

using namespace fly;
using namespace fly::wyvern;

namespace {
struct Pose {
    F4 right, controls, rotors, engine, origin;
    PilotFrame pilot{};
};

struct Deformed {
    F4 point, normal;
};

struct Chain {
    V3 origin, elbow, wrist;
    int part;
};

constexpr Chain skeleton[]{
    {{.183, -.241, 1.311}, {.21410345, -.13649142, .99953973}, {.041, .076, 1.088}, 7},
    {{-.183, -.241, 1.311}, {-.23934, -.29340, .99009}, {-.287, -.010, 1.009}, 8},
    {{.091, -.222, .826}, {.14717317, .23284751, .86590381}, {.130, .430, .424}, 9},
    {{-.091, -.222, .826}, {-.14717317, .23284751, .86590381}, {-.130, .430, .424}, 9}};

V3 grip(int part, V3 p, const Pose &pose) {
    if (part == 9) {
        return p + north * (std::copysign(.053, p.x) * pose.controls.z);
    }
    double lever = part == 7 ? .6 : .14;
    V3 axis = part == 7 ? V3{.072 * pose.controls.y, -.068 * pose.controls.x, 0}
                        : V3{0, .077 * (2 * pose.rotors.w - 1), 0};
    V3 pivot = part == 7 ? V3{0, .145, .497} : V3{-.292, .056, .862};
    double angle = std::asin(fly::length(axis) / lever);
    V3 k = unit(cross(zenith, axis));
    V3 r = p - pivot;
    return pivot + r * std::cos(angle) + cross(k, r) * std::sin(angle) +
           k * dot(k, r) * (1 - std::cos(angle));
}

} // namespace

int main() try {
    Builder b;
    b.aviator();
    b.pilot = b.indices.size();
    portrait::personalize(b);
    b.crew();
    size_t count = b.vertices.size();
    for (auto &chain : skeleton) {
        float weight = float(chain.part);
        for (auto p : {chain.origin, chain.elbow, chain.wrist}) {
            b.vertices.push_back({pack(p), pack(north), {0, 0, weight, 0}});
            weight += .25f;
        }
    }
    std::vector<Pose> poses;
    std::vector<PilotPose> body;
    for (int i = -4; i <= 4; ++i) {
        for (int j = -4; j <= 4; ++j) {
            float pitch = i * .25f, roll = j * .25f;
            body.push_back(seated::solve(
                HeadMotion(roll * HeadMotion::panStop,
                           pitch * (pitch < 0 ? -HeadMotion::lowStop : HeadMotion::highStop))));
            poses.push_back({pack(orientation(0, 0, roll * pi * .5).right),
                             {pitch, roll, pitch, 0},
                             {0, 0, 0, .5f + .5f * roll},
                             {0, .09f * pitch, 0, 0},
                             {0, 0, 0, (1.5f + .5f * roll) * (i < 0 ? -1.f : 1.f)},
                             PilotFrame::encode(body.back())});
        }
    }
    Gpu gpu;
    gpu.open();
    Buffer vertices, state, out;
    size_t n = b.vertices.size();
    vertices.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, b.vertices.data(), n * sizeof(Vertex));
    // Stay below the Vulkan 128 MiB minimum storage-buffer range even
    // with a dense pilot. Measure all 81 combinations in nine batches.
    constexpr size_t batch = 9;
    state.create(gpu, batch * sizeof(Pose), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    out.create(gpu, n * batch * sizeof(Deformed), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass pass;
    pass.compute(gpu, "pilot-check.comp", {storage(vertices), storage(state), storage(out)});
    double gripError = 0, boneError = 0, headGap = 1, crown = 0, minFoot = 10;
    size_t rigid = 0, flipped = 0, eyes = 0;
    double console = 1., inside = 1., ocularError = 0.;
    for (size_t begin = 0; begin < poses.size(); begin += batch) {
        std::copy_n(poses.data() + begin, batch, static_cast<Pose *>(state.ptr));
        auto cmd = gpu.begin();
        pass.bind(cmd, 0);
        vkCmdDispatch(cmd, (n + 63) / 64, batch, 1);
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

        for (size_t c = begin; c < begin + batch; ++c) {
            auto result = static_cast<Deformed *>(out.ptr) + (c - begin) * n;
            auto at = [&](size_t i) { return result[i].point.xyz(); };
            for (size_t i = 0; i < n; ++i) {
                auto p = at(i);
                double nn = norm2(result[i].normal.xyz());
                if (!(norm2(p) < 5. && nn > .4 && nn < 1.01)) {
                    std::fprintf(stderr, "Bad pilot vertex %zu at pose %zu, normal² %.4f\n", i, c,
                                 nn);
                    return 1;
                }
                auto &v = b.vertices[i];
                int part = int(v.param.z);
                if (part >= 7 && v.param.z == part + .5f) {
                    auto expected = grip(part, v.point.xyz(), poses[c]);
                    gripError = std::max(gripError, fly::length(p - expected));
                    if (i < count) {
                        ++rigid;
                    }
                }
                if (v.point.w == float(cornea)) {
                    auto expected = body[c].onHead(v.point.xyz());
                    ocularError = std::max(ocularError, fly::length(p - expected));
                    ++eyes;
                }
                if (part == 6 && v.param.z == 6.f) {
                    if (p.z >= 1.38) {
                        headGap = std::min(headGap, p.y + .392);
                    }
                    crown = std::max(crown, p.z);
                }
                if (part == 9) {
                    if (v.param.w == 12.f) {
                        if (p.y > .04 && p.y < .22 && p.z > .79 && p.z < .93) {
                            inside = std::min(inside, std::abs(p.x));
                        }
                        if (p.y > -.078 && p.y < .205 && p.z < (p.x < 0 ? .85 : .824)) {
                            console = std::min(console, .221 - std::abs(p.x));
                        }
                    }
                    minFoot = std::min(minFoot, p.z - .292);
                }
            }
            size_t k = count;
            for (auto &chain : skeleton) {
                boneError = std::max(boneError, std::abs(fly::length(at(k) - at(k + 1)) -
                                                         fly::length(chain.origin - chain.elbow)));
                boneError = std::max(boneError, std::abs(fly::length(at(k + 1) - at(k + 2)) -
                                                         fly::length(chain.elbow - chain.wrist)));
                k += 3;
            }
            for (size_t i = 0; i < b.indices.size(); i += 3) {
                unsigned ia = b.indices[i], ib = b.indices[i + 1], ic = b.indices[i + 2];
                V3 geometric = cross(at(ib) - at(ia), at(ic) - at(ia));
                if (norm2(geometric) < 1.e-19) {
                    continue;
                }
                V3 ref =
                    result[ia].normal.xyz() + result[ib].normal.xyz() + result[ic].normal.xyz();
                if (dot(geometric, ref) < 0. && flipped++ < 5) {
                    auto &v = b.vertices[ia];
                    std::printf("Flipped at pose %zu · part %.3f detail %.0f · %.3f %.3f %.3f\n", c,
                                v.param.z, v.param.w, v.point.x, v.point.y, v.point.z);
                }
            }
        }
    }
    std::printf("Pilot GPU · %zu poses · %zu rigid samples · max errors %.3f µm grip / %.3f µm "
                "bones · %zu flipped · head pad %.2f mm · crown z %.3f m · floor %.2f mm\n",
                poses.size(), rigid, gripError * 1.e6, boneError * 1.e6, flipped, headGap * 1000,
                crown, minFoot * 1000);
    std::printf("Eyes · %zu reflected samples · %.3f µm max error\n", eyes, 1.e6 * ocularError);
    std::printf("Thigh x minimum %.2f mm, console %.2f mm clearance\n", inside * 1e3,
                console * 1e3);
    return eyes && ocularError < 2.e-6 && gripError < 2.e-6 && boneError < 2.e-6 && console > 0. &&
                   inside > .065 && !flipped && headGap > 0 && crown < 1.70 && minFoot > 0
               ? 0
               : 2;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
