#include "solar_pages.hpp"
#include <stdexcept>

namespace fly {
namespace {
struct UV {
    float u, v;
};

// The box test supplies the two axis-aligned separating directions.
// Project the unit tile onto the three remaining triangle edge normals.
bool overlaps(UV a, UV b, UV c, float x, float y) {
    auto separated = [&](UV p, UV q, UV r) {
        float u = p.v - q.v, v = q.u - p.u;
        float offset = u * (x - p.u) + v * (y - p.v);
        float radius = .501f * (std::abs(u) + std::abs(v));
        float other = u * (r.u - p.u) + v * (r.v - p.v);
        return offset > radius + std::max(0.f, other) || offset < -radius + std::min(0.f, other);
    };
    return !separated(a, b, c) && !separated(b, c, a) && !separated(c, a, b);
}

struct Bounds {
    float x0 = 1.e7f, y0 = 1.e7f, x1 = -1.e7f, y1 = -1.e7f;

    void include(UV p) {
        x0 = std::min(x0, p.u);
        y0 = std::min(y0, p.v);
        x1 = std::max(x1, p.u);
        y1 = std::max(y1, p.v);
    }

    void include(UV a, UV b, UV c) {
        include(a);
        include(b);
        include(c);
    }

    template <class Emit> void visit(const SolarPages &pages, Emit emit) const {
        constexpr float gap = (SolarPages::apron + .125f) / SolarPages::pixels;
        const int x = std::max(0, int(std::floor(x0 - gap)));
        const int end = std::min(int(pages.width) - 1, int(std::floor(x1 + gap)));
        if (x > end) {
            return;
        }
        const int y = std::max(0, int(std::floor(y0 - gap)));
        const int top = std::min(int(pages.height) - 1, int(std::floor(y1 + gap)));
        for (int j = y; j <= top; ++j) {
            for (int i = x; i <= end; ++i) {
                emit(i, j, j * pages.width + i);
            }
        }
    }
};
} // namespace

void SolarPages::build(V3 light, const HeightMesh &terrain, std::span<const SiteVertex> structures,
                       F4 origin, std::span<const Stand::Tree> canopy) {
    if (structures.empty() || structures.size() % 3) {
        throw std::runtime_error("Invalid solar receivers");
    }
    // Tilt the chart by atan(1/4) so a nearly horizontal eave encounters
    // sixteen different sub-sample heights in a 4x4 footprint.
    V3 horizontal = unit(cross(light, zenith)), vertical = cross(horizontal, light);
    V3 u = unit(horizontal * 4. + vertical), v = cross(u, light);
    auto project = [&](float x, float y, float z) {
        auto a = layout.u, b = layout.v;
        return UV{x * a.x + y * a.y + z * a.z + a.w, x * b.x + y * b.y + z * b.z + b.w};
    };
    auto vertex = [&](const SiteVertex &p) { return project(p.x, p.y, p.z); };
    auto surface = [&](uint32_t i) {
        Bounds box;
        box.include(vertex(structures[i]), vertex(structures[i + 1]), vertex(structures[i + 2]));
        return box;
    };

    // Allocate for the receiving surface plus a filtering apron, never
    // a camera frustum. Coarsen uniformly if a larger site fills the pool.
    float edge = 8.f;
    for (;; edge *= 1.25f) {
        if (edge > 1024.f) {
            throw std::runtime_error("Outsize solar receiver set");
        }
        layout.u = pack(u / edge);
        layout.v = pack(v / edge);
        Bounds box;
        for (auto &p : structures) {
            box.include(vertex(p));
        }
        layout.u.w = 1 - std::floor(box.x0);
        layout.v.w = 1 - std::floor(box.y0);
        width = uint32_t(std::floor(box.x1) + layout.u.w) + 2;
        height = uint32_t(std::floor(box.y1) + layout.v.w) + 2;
        if (width > 1024 || height > 1024) {
            continue;
        }
        map.assign(width * height, 0);
        for (uint32_t i = 0; i < structures.size(); i += 3) {
            uint32_t code = structures[i].surface;
            auto normal = [&](int bit) { return double(int8_t(code >> bit)); };
            if (dot(light, V3{normal(0), normal(8), normal(16)}) < -.001) {
                continue;
            }
            UV a = vertex(structures[i]), b = vertex(structures[i + 1]),
               c = vertex(structures[i + 2]);
            surface(i).visit(*this, [&](int x, int y, uint32_t j) {
                if (!map[j] && overlaps(a, b, c, x + .5f, y + .5f)) {
                    map[j] = 1;
                }
            });
        }
        allocated = std::count(map.begin(), map.end(), 1);
        if (allocated <= columns * columns) {
            break;
        }
    }
    uint32_t rows = (allocated + columns - 1) / columns;
    layout.tile = {float(columns), float(rows), float(pixels), float(apron)};
    uint32_t slot = 0;
    for (auto &page : map) {
        if (page) {
            page = ++slot;
        }
    }
    if (!slot) {
        throw std::runtime_error("Empty receiver atlas");
    }

    // Each primitive is clipped by the vertex shader to only the physical
    // pages it can touch. A pair of 32-bit words supplies all addressing.
    triangles.clear();
    trees.clear();
    auto add = [&](std::vector<Ref> &list, uint32_t first, Bounds box) {
        box.visit(*this, [&](uint32_t x, uint32_t y, uint32_t j) {
            uint32_t id = map[j];
            if (!id) {
                return;
            }
            if (list.size() >= 4u << 20) {
                throw std::runtime_error("Excessive solar caster count");
            }
            list.push_back({first, x | (y << 10) | ((id - 1) << 20)});
        });
    };
    for (uint32_t i = 0; i < structures.size(); i += 3) {
        add(triangles, i | 0x80000000u, surface(i));
    }
    std::vector<UV> points;
    points.reserve(terrain.vertices.size());
    auto l = terrain.lattice;
    for (auto &p : terrain.vertices) {
        points.push_back(project(l.x + p.x * l.z, l.y + p.y * l.z, p.z));
    }
    for (uint32_t j = 0; j < terrain.patches.size(); ++j) {
        auto &patch = terrain.patches[j];
        for (uint32_t i = patch.first; i < patch.end; i += 3) {
            const auto *idx = terrain.indices.data() + i;
            Bounds box;
            box.include(points[idx[0]], points[idx[1]], points[idx[2]]);
            add(triangles, (j << 16) | (i - patch.first), box);
        }
    }
    for (uint32_t i = 0; i < canopy.size(); ++i) {
        auto t = canopy[i];
        float h = float(t.shape & 65535u) / 256, r = float(t.shape >> 16) / 256;
        UV q = project(origin.x + (t.xy & 65535u) / 16.f, origin.y + (t.xy >> 16) / 16.f,
                       t.base + h * .5f);
        // Enclose a rotated atlas quad of half extents 1.25 by 1.34
        // in normalized tree space, including the depth correction.
        auto extent = [&](V3 axis) {
            float z2 = float(axis.z * axis.z);
            return 1.84f * std::sqrt((1.f - z2) * r * r + z2 * .25f * h * h) / edge;
        };
        float a = extent(u), b = extent(v);
        add(trees, i, {q.u - a, q.v - b, q.u + a, q.v + b});
    }
    auto group = [](std::vector<Ref> &items, Starts &first) {
        auto batch = [](Ref r) { return (r.page >> 20) / (columns * rowsPerPass); };
        first.fill(0);
        for (auto r : items) {
            ++first[batch(r) + 1];
        }
        for (int i = 1; i <= passes; ++i) {
            first[i] += first[i - 1];
        }
        auto out = first;
        std::vector<Ref> ordered(items.size());
        for (auto r : items) {
            ordered[out[batch(r)]++] = r;
        }
        items.swap(ordered);
    };
    group(triangles, solidStart);
    group(trees, treeStart);
}
} // namespace fly
