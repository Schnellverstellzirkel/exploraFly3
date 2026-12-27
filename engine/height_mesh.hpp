#pragma once
#include "visibility.hpp"
#include <cstdint>
#include <span>
#include <vector>

namespace fly {

// Cell-centred, south-to-north UNORM16 survey in local metres. The bytes
// may be unaligned (ground packs concatenate rasters without padding).
struct HeightSurvey {
    std::span<const uint8_t> data;
    int side;
    float x0, y0, pitch, low, range;
    float sample(float x, float y) const;
};

// A nested pair of elevation surveys sharing a single manifold. All positions
// use the same integer lattice, including the coarse/fine transition.
struct HeightMesh {
    struct Vertex {
        uint16_t x, y;
        float z;
    };

    static_assert(sizeof(Vertex) == 8);

    struct Patch {
        uint32_t first, end;
        uint16_t x, y, width;
        float low, high;
    };

    struct Region {
        int x, y, width, stride;
        uint32_t first;
    };

    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Patch> patches;

    struct Bounds {
        uint16_t x0, y0, x1, y1;
    };

    std::vector<Bounds> bounds;
    Region far{}, near{};
    F4 lattice{};
    // Construct once, independently of camera trajectory, field of view or time.
    // Each XY segment identifies a physical interface that must retain
    // every surveyed corner of a touching cell, independent of error budget.
    void build(HeightSurvey outer, HeightSurvey inner, float feather, float precision,
               std::span<const F4> seams = {});
    // Evaluate the triangles used for visibility. Outside the surveyed extent
    // returns -infinity so callers can distinguish missing land from sea level.
    double height(double x, double y) const;

    template <class Draw> void visible(const Camera &camera, double aspect, Draw draw) const {
        page_detail::Plane planes[5];
        page_detail::cameraPlanes(camera, aspect, .1, planes);
        // Coalesce adjacent pages, including empty ones, into a single draw.
        uint32_t first = 0, end = 0;
        for (const Patch &p : patches) {
            if (p.first == p.end) {
                continue;
            }
            double extent = p.width * lattice.z;
            double x = lattice.x + p.x * lattice.z - camera.eye.x;
            double y = lattice.y + p.y * lattice.z - camera.eye.y;
            bool inside = true;
            for (auto [n, d] : planes) {
                V3 support{x + (n.x > 0 ? extent : 0), y + (n.y > 0 ? extent : 0),
                           (n.z > 0 ? p.high : p.low) - camera.eye.z};
                if (dot(n, support) + d < 0) {
                    inside = false;
                    break;
                }
            }
            if (inside) {
                if (p.first != end) {
                    if (first != end) {
                        draw(first, end - first);
                    }
                    first = p.first;
                }
                end = p.end;
            }
        }
        if (first != end) {
            draw(first, end - first);
        }
    }
};
} // namespace fly
