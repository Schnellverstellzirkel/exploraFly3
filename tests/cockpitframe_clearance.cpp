#include "cockpit.hpp"
#include "pass.hpp"
#include "pilot_pose.hpp"
#include <cstdio>
#include <map>

using namespace fly;
namespace w = fly::wyvern;

namespace {
// Same bindings as pilot-check.comp. Use the actual skinning shader and
// exercise simultaneous extreme inputs on each independent limb.
struct Pose {
    F4 right, controls, rotors, engine, origin;
    PilotFrame pilot{};
};

struct Vertex {
    F4 point, normal;
};

struct Bounds {
    V3 lo{9., 9., 9.}, hi{-9., -9., -9.};

    void extend(V3 p) {
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }
};

struct Face {
    V3 a, b, c;
    Bounds box;

    Face(V3 p, V3 q, V3 r) : a(p), b(q), c(r) {
        box.extend(a);
        box.extend(b);
        box.extend(c);
    }

    // Möller–Trumbore on both windings. Strict segment crossings
    // distinguish penetration from shared endpoints and resting contact.
    bool cut(V3 p, V3 q, V3 &hit) const {
        V3 e = b - a, f = c - a, d = q - p, t = p - a;
        V3 h = cross(d, f), k = cross(t, e);
        double det = dot(e, h);
        if (std::abs(det) < 1.e-16) {
            return false;
        }
        double u = dot(t, h) / det, v = dot(d, k) / det, r = dot(f, k) / det;
        if (u < 0. || v < 0. || u + v > 1. || r <= 0. || r >= 1.) {
            return false;
        }
        hit = p + d * r;
        return true;
    }

    bool crosses(const Face &g, V3 &hit) const {
        auto [l, h] = g.box;
        if (box.lo.x > h.x || box.lo.y > h.y || box.lo.z > h.z || box.hi.x < l.x ||
            box.hi.y < l.y || box.hi.z < l.z) {
            return false;
        }
        return cut(g.a, g.b, hit) || cut(g.b, g.c, hit) || cut(g.c, g.a, hit) || g.cut(a, b, hit) ||
               g.cut(b, c, hit) || g.cut(c, a, hit);
    }
};

// A cell records the faces overlapping its extent. Only process the
// first common cell for each pair when both faces span several cells.
struct Bins {
    static constexpr int cols = 32, rows = 24;
    std::array<std::vector<uint32_t>, cols * rows> cells;
    std::vector<Face> faces;
    std::map<std::pair<int, int>, Bounds> contacts;

    static int col(double y) { return std::clamp(int(20 * (y + .65)), 0, cols - 1); }

    static int row(double z) { return std::clamp(int(25 * (z - .275)), 0, rows - 1); }

    template <class F> void visit(const Bounds &b, F fn) {
        for (int i = col(b.lo.y); i <= col(b.hi.y); ++i) {
            for (int j = row(b.lo.z); j <= row(b.hi.z); ++j) {
                fn(i, j, cells[i * rows + j]);
            }
        }
    }

    explicit Bins(const w::Model &cabin) {
        auto at = [&](size_t k) { return cabin.vertices[cabin.indices[k]].point.xyz(); };
        faces.reserve(cabin.indices.size() / 3);
        for (size_t k = 0; k < cabin.indices.size(); k += 3) {
            faces.emplace_back(at(k), at(k + 1), at(k + 2));
            visit(faces.back().box, [&](int, int, auto &cell) { cell.push_back(k / 3); });
        }
    }

    void check(const w::Model &pilot, const Vertex *position) {
        auto at = [&](size_t k) { return position[pilot.indices[k]].point.xyz(); };
        for (size_t k = 0; k < pilot.indices.size(); k += 3) {
            int limb = int(pilot.vertices[pilot.indices[k]].param.z);
            if (limb < 7) {
                continue;
            }
            Face f(at(k), at(k + 1), at(k + 2));
            visit(f.box, [&](int i, int j, const auto &cell) {
                for (auto index : cell) {
                    const auto &g = faces[index];
                    if (i != col(std::max(g.box.lo.y, f.box.lo.y)) ||
                        j != row(std::max(g.box.lo.z, f.box.lo.z))) {
                        continue;
                    }
                    V3 p;
                    if (f.crosses(g, p)) {
                        contacts[{limb, int(index)}].extend(p);
                    }
                }
            });
        }
    }
};
} // namespace

int main() try {
    w::Builder pilot, cabin;
    pilot.aviator();
    pilot.crew();
    w::cockpitframe(cabin);
    Bins bins(cabin);
    constexpr int steps = 7;
    std::array<Pose, steps * steps> poses;
    for (int i = 0; i < steps * steps; ++i) {
        float roll = 2.f * (i % steps) / (steps - 1) - 1.f;
        float pitch = 2.f * (i / steps) / (steps - 1) - 1.f;
        float power = float(i) / (steps * steps - 1);
        poses[i] = {{1, 0, 0, 0},
                    {pitch, roll, 2 * power - 1, 0},
                    {0, 0, 0, power},
                    {},
                    {0, 0, 0, 1 + power}};
    }
    Gpu gpu;
    gpu.open();
    size_t n = pilot.vertices.size();
    Buffer mesh, state, points;
    mesh.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, pilot.vertices.data(),
                n * sizeof(w::Vertex));
    state.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, poses.data(), sizeof(poses));
    points.create(gpu, n * poses.size() * sizeof(Vertex), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass pass;
    pass.compute(gpu, "pilot-check.comp", {storage(mesh), storage(state), storage(points)});
    auto cmd = gpu.begin();
    pass.bind(cmd, 0);
    vkCmdDispatch(cmd, (n + 63) / 64, poses.size(), 1);
    VkMemoryBarrier2 bar{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    bar.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    bar.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    bar.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    bar.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo deps{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    deps.memoryBarrierCount = 1;
    deps.pMemoryBarriers = &bar;
    vkCmdPipelineBarrier2(cmd, &deps);
    gpu.finish(cmd);
    for (size_t i = 0; i < poses.size(); ++i) {
        bins.check(pilot, static_cast<const Vertex *>(points.ptr) + i * n);
    }
    std::printf("%zu poses, %zu frame triangles crossed by moving limbs\n", poses.size(),
                bins.contacts.size());
    std::map<int, Bounds> zones;
    for (auto [key, box] : bins.contacts) {
        auto [limb, face] = key;
        auto [p, q] = box;
        zones[limb].extend(p);
        zones[limb].extend(q);
        std::printf("limb %d frame %5d hit %.4f %.4f %.4f to %.4f %.4f %.4f m\n", limb, face, p.x,
                    p.y, p.z, q.x, q.y, q.z);
    }
    for (auto [limb, zone] : zones) {
        auto [p, q] = zone;
        std::printf("limb %d extent %.4f %.4f %.4f to %.4f %.4f %.4f m\n", limb, p.x, p.y, p.z, q.x,
                    q.y, q.z);
    }
    return bins.contacts.empty() ? 0 : 1;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
