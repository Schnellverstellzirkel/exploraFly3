#include "cockpit.hpp"
#include "framing.hpp"
#include "pass.hpp"
#include "pilot_pose.hpp"
#include <cstdio>
#include <stdexcept>

using namespace fly;
using namespace fly::wyvern;

namespace {
// The pilot-check shader runs the same skinning as wyvern.vert. Exercise
// the moving sleeves and trousers against the complete hard seat mesh.
struct Pose {
    F4 right, controls, rotors, engine, origin;
    PilotFrame pilot{};
};

struct Moved {
    F4 point, normal;
};

struct FaceBox {
    V3 a, b, c;
    V3 n = unit(cross(b - a, c - a));
    V3 lo{std::min({a.x, b.x, c.x}), std::min({a.y, b.y, c.y}), std::min({a.z, b.z, c.z})};
    V3 hi{std::max({a.x, b.x, c.x}), std::max({a.y, b.y, c.y}), std::max({a.z, b.z, c.z})};

    // Test a strict plane crossing. Coplanar contact and shared anchors
    // are expected, e.g. where the base of each shoe meets the floor.
    bool cut(V3 x, V3 y, V3 &hit) const {
        double g = dot(x - a, n), h = dot(y - a, n);
        if (g * h >= 0.) {
            return false;
        }
        V3 p = x + (y - x) * (g / (g - h));
        if (dot(cross(b - a, p - a), n) < -1.e-16 || dot(cross(c - b, p - b), n) < -1.e-16 ||
            dot(cross(a - c, p - c), n) < -1.e-16) {
            return false;
        }
        hit = p;
        return true;
    }

    bool crosses(const FaceBox &f, V3 &p) const {
        if (lo.x > f.hi.x || lo.y > f.hi.y || lo.z > f.hi.z || hi.x < f.lo.x || hi.y < f.lo.y ||
            hi.z < f.lo.z) {
            return false;
        }
        return cut(f.a, f.b, p) || cut(f.b, f.c, p) || cut(f.c, f.a, p) || f.cut(a, b, p) ||
               f.cut(b, c, p) || f.cut(c, a, p);
    }
};

// Bins along the length of the fuselage avoid testing every triangle
// of the aircraft against every index in the seat.
struct Fixture {
    std::array<std::vector<FaceBox>, 16> rows;
    V3 lo{1., 1., 2.}, hi{-1., -1., 0.};

    static int bin(double y) { return std::clamp(int(20 * (y + .7)), 0, 15); }

    explicit Fixture(const Builder &b) {
        auto at = [&](size_t i) -> const Vertex & { return b.vertices[b.indices[i]]; };
        for (size_t i = 0; i < b.indices.size(); i += 3) {
            // Cloth and soft packs compress against the thighs and torso.
            if (at(i).point.w == float(leather)) {
                continue;
            }
            FaceBox f{at(i).point.xyz(), at(i + 1).point.xyz(), at(i + 2).point.xyz()};
            lo = {std::min(lo.x, f.lo.x), std::min(lo.y, f.lo.y), std::min(lo.z, f.lo.z)};
            hi = {std::max(hi.x, f.hi.x), std::max(hi.y, f.hi.y), std::max(hi.z, f.hi.z)};
            for (int j = bin(f.lo.y); j <= bin(f.hi.y); ++j) {
                rows[j].push_back(f);
            }
        }
    }

    bool clear(const Builder &b, const Moved *m = nullptr) const {
        auto at = [&](size_t i) {
            uint32_t k = b.indices[i];
            return (m ? m[k].point : b.vertices[k].point).xyz();
        };
        for (size_t i = 0; i < b.indices.size(); i += 3) {
            if (m && int(b.vertices[b.indices[i]].param.z) < 7) {
                continue;
            }
            FaceBox f{at(i), at(i + 1), at(i + 2)};
            if (!std::isfinite(norm2(f.a) + norm2(f.b) + norm2(f.c))) {
                throw std::runtime_error("nonfinite collision geometry");
            }
            if (lo.x > f.hi.x || lo.y > f.hi.y || lo.z > f.hi.z || hi.x < f.lo.x || hi.y < f.lo.y ||
                hi.z < f.lo.z) {
                continue;
            }
            for (int j = bin(f.lo.y); j <= bin(f.hi.y); ++j) {
                for (auto &g : rows[j]) {
                    V3 p;
                    if (!g.crosses(f, p)) {
                        continue;
                    }
                    // The rear clamps seat into the bulkhead. Their feet
                    // contact the floor at the same height as the lining.
                    if (!m && std::abs(p.x) < .136 &&
                        (std::abs(p.z - .292) < 1.e-6 ||
                         (std::abs(p.y + .59) < 1.e-6 && p.z >= 1.005 && p.z <= 1.049))) {
                        continue;
                    }
                    std::printf("Seat interference at %.6f %.6f %.6f m\n", p.x, p.y, p.z);
                    return false;
                }
            }
        }
        return true;
    }
};

void movingLimbs(const Fixture &fixture) {
    Builder pilot;
    pilot.aviator();
    pilot.crew();
    size_t n = pilot.vertices.size();
    std::array<Pose, 25> poses;
    for (int i = 0; i < int(poses.size()); ++i) {
        float pitch = .5f * (i % 5 - 2), roll = .5f * (i / 5 - 2);
        float pedal = (i - 12) / 12.f;
        poses[i] = {{1, 0, 0, 0},
                    {pitch, roll, pedal, 0},
                    {0, 0, 0, .5f + .5f * roll},
                    {},
                    {0, 0, 0, -1.5f - .5f * roll}};
    }
    Gpu gpu;
    gpu.open();
    Buffer vertices, state, out;
    vertices.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, pilot.vertices.data(),
                    n * sizeof(Vertex));
    state.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, poses.data(), sizeof(poses));
    out.create(gpu, n * poses.size() * sizeof(Moved), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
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
    auto result = static_cast<const Moved *>(out.ptr);
    for (size_t i = 0; i < poses.size(); ++i) {
        if (!fixture.clear(pilot, result + i * n)) {
            std::printf("Pilot pose %zu\n", i);
            throw std::runtime_error("moving limb through seat");
        }
    }
    std::printf("%zu pilot poses clear of hard seat surfaces\n", poses.size());
}
} // namespace

int main() try {
    Builder seatMesh, cabin;
    seatInterior(seatMesh);
    Fixture fixture(seatMesh);
    cockpitframe(cabin);
    framing(cabin);
    controls(cabin);
    if (!fixture.clear(cabin)) {
        throw std::runtime_error("cockpit structure through seat");
    }
    std::printf("Tub, canopy frame and neutral controls clear except floor and clamp contacts\n");
    movingLimbs(fixture);
} catch (const std::exception &e) {

    std::fprintf(stderr, "Seat fit failed: %s\n", e.what());
    return 1;
}
