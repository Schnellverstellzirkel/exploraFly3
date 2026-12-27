#include "loft.hpp"
#include "pass.hpp"
#include "pilot_pose.hpp"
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

// Point against a closed triangle. For an outside projection at least
// one edge is nearest. Degenerate triangles reduce to segments.
double distance2(V3 p, V3 a, V3 b, V3 c) {
    V3 n = cross(b - a, c - a);
    if (norm2(n) > 1.e-20 && dot(cross(b - a, p - a), n) >= 0 && dot(cross(c - b, p - b), n) >= 0 &&
        dot(cross(a - c, p - c), n) >= 0) {
        double d = dot(p - a, n);
        return d * d / norm2(n);
    }
    auto edge = [&](V3 x, V3 y) {
        V3 e = y - x;
        return norm2(p - x - e * std::clamp(dot(p - x, e) / std::max(1.e-20, norm2(e)), 0., 1.));
    };
    return std::min({edge(a, b), edge(b, c), edge(c, a)});
}

struct Bounds {
    V3 lo{}, hi{};

    Bounds(V3 a, V3 b, V3 c) {
        lo = {std::min({a.x, b.x, c.x}), std::min({a.y, b.y, c.y}), std::min({a.z, b.z, c.z})};
        hi = {std::max({a.x, b.x, c.x}), std::max({a.y, b.y, c.y}), std::max({a.z, b.z, c.z})};
    }

    bool near(const Bounds &other, double d) const {
        return hi.x + d >= other.lo.x && lo.x - d <= other.hi.x && hi.y + d >= other.lo.y &&
               lo.y - d <= other.hi.y && hi.z + d >= other.lo.z && lo.z - d <= other.hi.z;
    }
};

// The ring centre is the mean of the ten distinct sweep vertices.
// Sample the deformed centreline through each pair of rings at <= 1 mm.
// The half-step allowance bounds the unsampled nearest-point error.
template <class Point> double hoseGap(const Builder &b, Point at, int limb, int &ring, int &kit) {
    std::vector<V3> line;
    for (size_t i = 0; i < b.vertices.size(); ++i) {
        auto &v = b.vertices[i];
        if (v.point.w != float(clothing) || v.param.w != 10.f || v.param.x != 0.f) {
            continue;
        }
        V3 centre{};
        for (int j = 0; j < 10; j++) {
            centre += at(i + j) * .1;
        }
        line.push_back(centre);
    }
    if (line.size() < 2) {
        throw std::runtime_error("No oxygen hose");
    }
    double nearest = .028;
    for (size_t i = 1; i < line.size(); i++) {
        auto start = line[i - 1], axis = line[i] - start;
        int steps = int(std::ceil(fly::length(axis) * 1000.));
        if (!steps) {
            continue;
        }
        Bounds box(start, line[i], start);
        for (size_t j = 0; j < b.indices.size(); j += 3) {
            auto &v = b.vertices[b.indices[j]];
            if (int(v.param.z) != limb) {
                continue;
            }
            V3 a = at(b.indices[j]), q = at(b.indices[j + 1]), r = at(b.indices[j + 2]);
            if (!box.near(Bounds(a, q, r), nearest)) {
                continue;
            }
            for (int k = 0; k <= steps; k++) {
                V3 p = start + axis * (double(k) / steps);
                double d2 = distance2(p, a, q, r);
                if (d2 < nearest * nearest) {
                    nearest = std::sqrt(d2);
                    ring = i;
                    kit = int(v.param.w);
                }
            }
        }
    }
    return nearest - .013 - .0005;
}
} // namespace

int main() try {
    Builder b;
    b.aviator();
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
    for (int i = -4; i <= 4; ++i) {
        for (int j = -4; j <= 4; ++j) {
            float pitch = i * .25f, roll = j * .25f;
            poses.push_back({pack(orientation(0, 0, roll * pi * .5).right),
                             {pitch, roll, pitch, 0},
                             {0, 0, 0, .5f + .5f * roll},
                             {0, .09f * pitch, 0, 0},
                             {0, 0, 0, (1.5f + .5f * roll) * (i < 0 ? -1.f : 1.f)}});
        }
    }
    Gpu gpu;
    gpu.open();
    Buffer vertices, state, out;
    size_t n = b.vertices.size();
    vertices.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, b.vertices.data(), n * sizeof(Vertex));
    state.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, poses.data(),
                 poses.size() * sizeof(Pose));
    out.create(gpu, n * poses.size() * sizeof(Deformed), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass pass;
    pass.compute(gpu, "pilot-check.comp", {storage(vertices), storage(state), storage(out)});
    auto cmd = gpu.begin();
    pass.bind(cmd, 0);
    vkCmdDispatch(cmd, (n + 63) / 64, poses.size(), 1);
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
    double gripError = 0, boneError = 0, headGap = 1, crown = 0, minFoot = 10;
    size_t rigid = 0, flipped = 0, fixed = 0;
    double gap = 1., console = 1., inside = 1.;
    int closestRing = -1, closestKit = -1;
    double clearance = 1., motion = 0.;
    for (size_t c = 0; c < poses.size(); ++c) {
        auto result = static_cast<Deformed *>(out.ptr) + c * n;
        auto at = [&](size_t i) { return result[i].point.xyz(); };
        for (size_t i = 0; i < n; ++i) {
            auto p = at(i);
            double nn = norm2(result[i].normal.xyz());
            if (!(norm2(p) < 5. && nn > .4 && nn < 1.01)) {
                std::fprintf(stderr, "Bad pilot vertex %zu at pose %zu, normal² %.4f\n", i, c, nn);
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
            if (v.param.z == 6.25f) {
                motion = std::max(motion, fly::length(p - v.point.xyz()));
                ++fixed;
            }
            if (part == 6 && v.param.w == 10.f && v.point.w == float(wyvern::clothing)) {
                V3 elbow = at(count + 1), toWrist = at(count + 2) - elbow;
                double u = std::clamp(dot(p - elbow, toWrist) / norm2(toWrist), 0., 1.);
                clearance =
                    std::min(clearance, fly::length(p - elbow - toWrist * u) - .062 + .013 * u);
            }
            if (part == 6 && p.z >= 1.38) {
                headGap = std::min(headGap, p.y + .392);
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
        int ring = -1, kit = -1;
        double g = hoseGap(b, at, 7, ring, kit);
        if (g < gap) {
            gap = g;
            closestKit = kit;
            closestRing = ring;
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
            V3 ref = result[ia].normal.xyz() + result[ib].normal.xyz() + result[ic].normal.xyz();
            if (dot(geometric, ref) < 0. && flipped++ < 5) {
                auto &v = b.vertices[ia];
                std::printf("Flipped at pose %zu · part %.3f detail %.0f · %.3f %.3f %.3f\n", c,
                            v.param.z, v.param.w, v.point.x, v.point.y, v.point.z);
            }
        }
    }
    std::printf("Pilot GPU · %zu poses · %zu rigid samples · max errors %.3f µm grip / %.3f µm "
                "bones · %zu flipped · head pad %.2f mm · crown z %.3f m · floor %.2f mm\n",
                poses.size(), rigid, gripError * 1.e6, boneError * 1.e6, flipped, headGap * 1000,
                crown, minFoot * 1000);
    std::printf("Hoses · %zu fixed vertices · %.3f µm motion · %.2f mm to forearm envelope\n",
                fixed, motion * 1.e6, clearance * 1000);
    std::printf("Thigh x minimum %.2f mm, console %.2f mm clearance. Forearm and hand to oxygen "
                "hose %.2f mm at ring %d kit %d\n",
                inside * 1e3, console * 1e3, gap * 1e3, closestRing, closestKit);
    return fixed > 0 && motion < 1.e-6 && clearance > 0 && gripError < 2.e-6 && boneError < 2.e-6 &&
                   console > 0. && inside > .065 && gap > 0. && !flipped && headGap > 0 &&
                   crown < 1.70 && minFoot > 0
               ? 0
               : 2;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
