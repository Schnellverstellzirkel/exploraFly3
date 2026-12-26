#pragma once
#include "../aircraftlight/oracle.hpp"

namespace {
struct FirstHit {
    int index = -1;
    double distance = 1.e7;
};

struct Trace {
    const Model &mesh;
    CpuTree tree;

    explicit Trace(const Model &m) : mesh(m), tree(mesh) {}

    void search(CpuRay ray, FirstHit &best, bool eyeRay, uint32_t i = 0) const {
        auto &node = tree.nodes[i];
        V3 a = hadamard(node.lo - ray.p, ray.inv), b = hadamard(node.hi - ray.p, ray.inv);
        double lo = std::max({std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z), 0.});
        double hi =
            std::min({std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z), best.distance});
        if (lo > hi) {
            return;
        }
        if (node.left) {
            search(ray, best, eyeRay, node.left);
            search(ray, best, eyeRay, node.right);
            return;
        }
        for (uint32_t j = node.begin; j < node.end; ++j) {
            auto &face = tree.faces[j];
            if (eyeRay && face.first >= mesh.hull && face.first < mesh.pilot) {
                continue;
            }
            double k = dot(face.n, ray.d);
            if (std::abs(k) < 1e-21) {
                continue;
            }
            double t = dot(face.n, face.a - ray.p) / k;
            if (t < .000005 || t >= best.distance) {
                continue;
            }
            if (face.blocks(ray)) {
                best = {int(j), t};
            }
        }
    }

    FirstHit first(V3 p, V3 dir, bool primary = false) const {
        FirstHit hit;
        search({p, dir, {1. / dir.x, 1. / dir.y, 1. / dir.z}}, hit, primary);
        return hit;
    }

    const Vertex &vertex(const CpuTriangle &tri) const {
        return mesh.vertices[mesh.indices[tri.first]];
    }
};

} // namespace
