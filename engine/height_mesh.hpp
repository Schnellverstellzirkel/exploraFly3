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
    struct Band {
        F4 axis;
        float radius, tolerance;
    };
    std::span<const Band> bands{};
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

    static constexpr int reductions = 3;

    struct Range {
        uint32_t first{}, end{};
        float metres{};
    };

    struct Patch {
        uint32_t first, end;
        uint16_t x, y, width;
        float low, high;
        uint32_t vertexBase{};
        Range alternate[reductions]{};
    };

    struct Region {
        int x, y, width, stride;
        uint32_t first;
    };

    // The global CPU mesh retains shared indices. Consecutive draw
    // ranges reuse a 16-bit vertex address space on the GPU. Only
    // vertices crossing between address spaces need a second copy.
    struct Packed {
        struct Entry {
            uint32_t start, base;
        };

        std::vector<Entry> directory;
        std::vector<Vertex> vertices;
        std::vector<uint16_t> indices;
    };

    Packed pack(std::span<const uint32_t> render);

    size_t indexOffset() const { return patches.size() * sizeof(Packed::Entry); }

    template <class Draw> void fullResolution(Draw draw) const {
        uint32_t first = 0, base = 0;
        for (auto &p : patches) {
            if (base != p.vertexBase) {
                if (p.first != first) {
                    draw(first, p.first - first, base);
                }
                first = p.first;
                base = p.vertexBase;
            }
        }
        if (first != indices.size()) {
            draw(first, uint32_t(indices.size()) - first, base);
        }
    }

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
               std::span<const F4> seams = {}, std::vector<uint32_t> *render = nullptr);
    // Evaluate the triangles used for visibility. Outside the surveyed extent
    // returns -infinity so callers can distinguish missing land from sea level.
    double height(double x, double y) const;

    // The projected vertical displacement is f*dz*(r.z - x*fwd.z,
    // u.z - y*fwd.z)/depth. Bound its norm over the whole view and
    // use the closest depth anywhere in the patch. Roll needs no special case.
    template <class Draw>
    void visible(const Camera &camera, double aspect, Draw draw, unsigned height = 0,
                 double pixelBudget = .32) const {
        auto f = camera.axes.forward;
        double vertical = std::tan(camera.verticalFov * .5);
        double corner = vertical * std::hypot(aspect * (1 + std::abs(camera.offsetX)),
                                              1 + std::abs(camera.offsetY));
        double gain = std::hypot(camera.axes.right.z, camera.axes.up.z) + std::abs(f.z) * corner;
        double perMetre = height ? pixelBudget * (2 * vertical) / (height * gain) : 0.;
        page_detail::Plane planes[5];
        page_detail::cameraPlanes(camera, aspect, .1, planes);
        // Coalesce adjacent pages, including empty ones, into a single draw.
        uint32_t first = 0, end = 0, base = 0;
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
                uint32_t start = p.first, finish = p.end;
                if (height) {
                    double depth = f.x * (x + (f.x < 0 ? extent : 0)) +
                                   f.y * (y + (f.y < 0 ? extent : 0)) +
                                   f.z * ((f.z < 0 ? p.high : p.low) - camera.eye.z);
                    double budget = perMetre * depth;
                    for (auto &range : p.alternate) {
                        if (range.end && range.metres <= budget) {
                            start = range.first;
                            finish = range.end;
                        }
                    }
                }
                if (start != end || p.vertexBase != base) {
                    if (first != end) {
                        draw(first, end - first, base);
                    }
                    first = start;
                    base = p.vertexBase;
                }
                end = finish;
            }
        }
        if (first != end) {
            draw(first, end - first, base);
        }
    }
};
} // namespace fly
