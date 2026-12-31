#pragma once
#include "pass.hpp"
#include "space.hpp"
#include "visibility.hpp"
#include <vector>

namespace fly::traveler {
// Cabin dimensions are in the local basis of the reference head pose.
// At draw time, these vertices follow the airframe, independently of the lens.
struct Vertex {
    F4 point, normal, coordinates;
};

struct Batch {
    uint32_t first, count;
    V3 centre, half;
};

// Transform the actual jittered frustum once, then evaluate the support
// point of each box. The bounds include the whole throw of both yokes.
// Adjacent visible sections keep sharing a draw and one index buffer.
inline void visible(const std::vector<Batch> &batches, const Camera &camera, double aspect,
                    const Axes &axes, V3 eye, auto emit) {
    page_detail::Plane planes[5];
    page_detail::cameraPlanes(camera, aspect, .0001, planes);
    for (auto &p : planes) {
        p.n = axes.local(p.n);
    }
    uint32_t first = 0, count = 0;
    for (const auto &b : batches) {
        V3 d = b.centre - eye;
        bool outside = false;
        for (auto &p : planes) {
            V3 n{std::abs(p.n.x), std::abs(p.n.y), std::abs(p.n.z)};
            if (dot(p.n, d) + p.d + dot(n, b.half) < 0.) {
                outside = true;
                break;
            }
        }
        if (!outside) {
            if (!count) {
                first = b.first;
            }
            count += b.count;
        } else if (count) {
            emit(first, count);
            count = 0;
        }
    }
    if (count) {
        emit(first, count);
    }
}

struct Geometry {
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    std::vector<Batch> batches;
};

Geometry interior();
} // namespace fly::traveler
