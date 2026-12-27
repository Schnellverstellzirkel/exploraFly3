#include "height_mesh.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace fly {

float HeightSurvey::sample(float x, float y) const {
    float u = std::clamp((x - x0) / pitch - .5f, 0.f, float(side - 1));
    float v = std::clamp((y - y0) / pitch - .5f, 0.f, float(side - 1));
    int a = std::min(int(u), side - 2), b = std::min(int(v), side - 2);
    auto row = [&](int j) {
        uint16_t h[2];
        std::memcpy(h, data.data() + 2 * (j * side + a), sizeof(h));
        return float(h[0]) + (h[1] - h[0]) * (u - a);
    };
    float p = row(b);
    return low + (p + (row(b + 1) - p) * (v - b)) * (range / 65535.f);
}

namespace {
constexpr int page = 64;
constexpr uint32_t block = 3 * 16;

struct Sample {
    float z, tolerance;
    float error{};
    uint32_t address = UINT32_MAX;
};

// The two triangles incident to a hypotenuse share one decision at its
// midpoint. Process both before any larger triangle can consume that result.
struct Builder {
    HeightMesh &mesh;
    HeightMesh::Region region;
    bool inner;
    const int side = region.width / region.stride;
    const int row = side + 1;
    std::vector<Sample> samples = std::vector<Sample>(row * row);

    template <bool replay> void measure(int a, int b, int c, bool hasChildren) {
        int m = (a + b) / 2;
        Sample &mid = samples[m];
        if (replay ? mid.address == UINT32_MAX : mid.error >= 1.f) {
            return;
        }
        float delta = std::abs(mid.z - .5f * (samples[a].z + samples[b].z));
        // Push the strictest tolerance up the same binary tree as the
        // accumulated residual. An ancestor outside the band can still
        // move a sample inside it. Replay measures absolute metres.
        if constexpr (!replay) {
            if (inner && hasChildren) {
                mid.tolerance = std::min({mid.tolerance, samples[(a + c) / 2].tolerance,
                                          samples[(b + c) / 2].tolerance});
            }
        }
        float e = delta / mid.tolerance;
        if (hasChildren) {
            e += std::max(samples[(a + c) / 2].error, samples[(b + c) / 2].error);
        }
        mid.error = std::max(mid.error, e);
    }

    template <bool replay = false> void refine() {
        for (int s = 1; s < page; s *= 2) {
            for (int y = 0; y < side; y += 2 * s) {
                for (int x = 0; x < side; x += 2 * s) {
                    int a = y * row + x, b = a + 2 * s, c = a + 2 * s * row, d = c + 2 * s,
                        m = (a + d) / 2;
                    measure<replay>(a, b, m, s > 1);
                    measure<replay>(b, d, m, s > 1);
                    measure<replay>(d, c, m, s > 1);
                    measure<replay>(c, a, m, s > 1);
                }
            }
            for (int y = 0; y < side; y += 2 * s) {
                for (int x = 0; x < side; x += 2 * s) {
                    int a = y * row + x, b = a + 2 * s, c = a + 2 * s * row, d = c + 2 * s;
                    // Every pair of root triangles uses the same diagonal.
                    // Subdivision puts a diagonal from each corner to the centre.
                    if (s * 2 < page && ((x ^ y) & (s * 2))) {
                        measure<replay>(b, c, a, true);
                        measure<replay>(c, b, d, true);
                    } else {
                        measure<replay>(a, d, b, true);
                        measure<replay>(d, a, c, true);
                    }
                }
            }
        }
    }

    uint32_t vertex(int node, HeightMesh::Patch &p) {
        Sample &q = samples[node];
        p.low = std::min(p.low, q.z);
        p.high = std::max(p.high, q.z);
        if (q.address == UINT32_MAX) {
            q.address = uint32_t(mesh.vertices.size());
            mesh.vertices.push_back({uint16_t(region.x + node % row * region.stride),
                                     uint16_t(region.y + node / row * region.stride), q.z});
        }
        return q.address;
    }

    bool within(int i) const {
        int u = i % row * region.stride - mesh.near.x, v = i / row * region.stride - mesh.near.y;
        return u >= 0 && v >= 0 && u <= mesh.near.width && v <= mesh.near.width;
    }

    void triangle(int a, int b, int c, int levels, HeightMesh::Patch &p) {
        if (!inner && within(a) && within(b) && within(c)) {
            return;
        }
        int m = (a + b) / 2;
        if (levels && samples[m].error >= 1.f) {
            triangle(c, a, m, levels - 1, p);
            triangle(b, c, m, levels - 1, p);
            return;
        }
        if (!inner) {
            // Every coarse edge on the hole is exactly one cell long. Split
            // only that edge into a fan. Its vertices are the actual fine
            // perimeter vertices, with no second evaluation or skirt.
            for (int edge = 0; edge < 3; ++edge) {
                if (within(a) && within(b) && (a % row == b % row || a / row == b / row)) {
                    auto &s = mesh.near;
                    auto index = [&](int i) {
                        int u = i % row * region.stride - s.x;
                        int v = i / row * region.stride - s.y;
                        return v * (s.width + 1) + u;
                    };
                    int first = index(a), step = (index(b) - first) / region.stride;
                    uint32_t opposite = vertex(c, p);
                    uint32_t prev = perimeter(first);
                    for (int i = 1; i <= region.stride; ++i) {
                        auto next = perimeter(first + i * step);
                        mesh.indices.insert(mesh.indices.end(), {prev, next, opposite});
                        p.low = std::min(p.low, mesh.vertices[prev].z);
                        p.high = std::max(p.high, mesh.vertices[prev].z);
                        prev = next;
                    }
                    p.low = std::min(p.low, mesh.vertices[prev].z);
                    p.high = std::max(p.high, mesh.vertices[prev].z);
                    return;
                }
                std::swap(a, b);
                std::swap(b, c);
            }
        }
        mesh.indices.push_back(vertex(a, p));
        mesh.indices.push_back(vertex(b, p));
        mesh.indices.push_back(vertex(c, p));
    }

    uint32_t perimeter(int i) const {
        int last = mesh.near.width, u = i % (last + 1), v = i / (last + 1);
        return v == 0 ? u : v == last ? 2 * last + u : u == 0 ? last + v : 3 * last + v;
    }

    // Only collapse whole subtrees of the original triangulation. On
    // a child facet the error of deleting its parent midpoint is affine,
    // bounded by its magnitude at that midpoint. Adding the maximum
    // child bound therefore covers every point of the original surface.
    float reduce(int a, int b, int c, int levels, float allowed, std::vector<uint32_t> &out) const {
        float loss = 0;
        if (levels) {
            int m = (a + b) / 2;
            auto &q = samples[m];
            if (q.address != UINT32_MAX) {
                if (q.error > allowed) {
                    float left = reduce(c, a, m, levels - 1, allowed, out);
                    return std::max(left, reduce(b, c, m, levels - 1, allowed, out));
                }
                loss = q.error;
            }
        }
        out.push_back(samples[a].address);
        out.push_back(samples[b].address);
        out.push_back(samples[c].address);
        return loss;
    }

    void alternates(std::array<std::vector<uint32_t>, HeightMesh::reductions> &all) {
        for (int j = 0; j <= side; ++j) {
            for (int i = 0; i <= side; ++i) {
                auto &q = samples[j * row + i];
                // Retain every original edge sample and every contact. Two
                // neighbours may now use any pair of levels independently.
                bool fixed = q.address != UINT32_MAX &&
                             (i % page == 0 || j % page == 0 || std::isinf(q.error));
                q.error = fixed ? INFINITY : 0;
                q.tolerance = 1;
            }
        }
        refine<true>();
        uint32_t which = region.first;
        for (int y = 0; y < side; y += page) {
            for (int x = 0; x < side; x += page) {
                auto &p = mesh.patches[which++];
                if (p.first == p.end) {
                    continue;
                }
                // Keep the coarse perimeter fan exact, including the
                // non-grid indices that it shares with the fine sheet.
                auto &s = mesh.near;
                if (!inner && p.x <= s.x + s.width && p.y <= s.y + s.width &&
                    p.x + p.width >= s.x && p.y + p.width >= s.y) {
                    continue;
                }
                int a = y * row + x, b = a + page, c = a + page * row, d = c + page;
                uint32_t previous = p.end - p.first;
                constexpr float cut[]{.18f, .42f, 1.05f};
                for (int j = 0; j < HeightMesh::reductions; ++j) {
                    auto &idx = all[j];
                    uint32_t first = idx.size();
                    float allowed = cut[j] * (inner ? 1 : 6);
                    constexpr int levels = 2 * std::countr_zero(unsigned(page));
                    float error = reduce(a, d, b, levels, allowed, idx);
                    error = std::max(error, reduce(d, a, c, levels, allowed, idx));
                    uint32_t size = idx.size() - first;
                    if (size * 5 >= previous * 4) {
                        idx.resize(first);
                    } else {
                        p.alternate[j] = {first, first + size, error};
                        previous = size;
                    }
                }
            }
        }
    }

    void generate() {
        refine();
        for (int y = 0; y < side; y += page) {
            for (int x = 0; x < side; x += page) {
                auto &p = mesh.patches.emplace_back();
                p.x = uint16_t(region.x + x * region.stride);
                p.y = uint16_t(region.y + y * region.stride);
                p.width = uint16_t(page * region.stride);
                p.first = uint32_t(mesh.indices.size());
                p.low = INFINITY;
                p.high = -INFINITY;
                int a = y * row + x, b = a + page, c = a + page * row, d = c + page;
                constexpr int levels = 2 * std::countr_zero(unsigned(page));
                triangle(a, d, b, levels, p);
                triangle(d, a, c, levels, p);
                p.end = uint32_t(mesh.indices.size());
            }
        }
    }
};
} // namespace

void HeightMesh::build(HeightSurvey outer, HeightSurvey inner, float feather, float precision,
                       std::span<const F4> seams, std::vector<uint32_t> *render) {
    auto valid = [](HeightSurvey s) {
        return s.side >= 2 && s.side <= 4096 && s.data.size() == 2u * s.side * s.side &&
               s.pitch > 0 && s.range > 0 && std::isfinite(s.x0 + s.y0 + s.pitch + s.range + s.low);
    };
    if (!valid(outer) || !valid(inner) || outer.side % page || !(precision > 0) || !(feather > 0)) {
        throw std::invalid_argument("Invalid nested elevation survey");
    }
    // Match or slightly oversample the detailed grid. Anchor every 2^k-th
    // vertex to a coarse sample centre so there is no subpixel drift.
    int stride = 1;
    while (stride < page && stride * inner.pitch < outer.pitch) {
        stride *= 2;
    }
    if (outer.side * stride > 65535 || outer.pitch > stride * inner.pitch) {
        throw std::invalid_argument("Elevation survey exceeds the fine lattice");
    }
    lattice = {outer.x0 + outer.pitch * .5f, outer.y0 + outer.pitch * .5f, outer.pitch / stride, 0};
    if (!(inner.x0 >= lattice.x && inner.y0 >= lattice.y &&
          inner.x0 + inner.side * inner.pitch <= lattice.x + outer.side * outer.pitch &&
          inner.y0 + inner.side * inner.pitch <= lattice.y + outer.side * outer.pitch)) {
        throw std::invalid_argument("Surveys are not nested");
    }
    int x = int(std::floor((inner.x0 - lattice.x) / outer.pitch)) - 1;
    int y = int(std::floor((inner.y0 - lattice.y) / outer.pitch)) - 1;
    float span = inner.side * inner.pitch;
    int w = int(std::ceil((std::max(inner.x0 - lattice.x - x * outer.pitch,
                                    inner.y0 - lattice.y - y * outer.pitch) +
                           span) /
                          outer.pitch)) +
            1;
    int width = ((w * stride + page - 1) / page) * page;
    if (x < 1 || y < 1 || std::max(x, y) * stride + width >= outer.side * stride || width > 4096) {
        throw std::invalid_argument("Detailed survey must fit inside the coarse survey");
    }
    std::array<std::vector<uint32_t>, reductions> levels;
    vertices.clear();
    indices.clear();
    patches.clear();
    near = {x * stride, y * stride, width, 1, 0};
    {
        Builder fine{*this, near, true};
        vertices.resize(4 * width);
        for (int j = 0; j <= width; ++j) {
            for (int i = 0; i <= width; ++i) {
                int node = j * fine.row + i;
                auto &q = fine.samples[node];
                float u = lattice.x + (near.x + i) * lattice.z,
                      v = lattice.y + (near.y + j) * lattice.z;
                float a = u - inner.x0, b = v - inner.y0;
                float edge = std::min({a, b, span - a, span - b});
                float t = std::clamp(edge / feather, 0.f, 1.f);
                float coarse = outer.sample(u, v);
                q.z = coarse + (inner.sample(u, v) - coarse) * (t * t * (3 - 2 * t));
                q.tolerance = precision;
                if (i == 0 || j == 0 || i == width || j == width) {
                    q.error = 1;
                    q.address = fine.perimeter(node);
                    vertices[q.address] = {uint16_t(near.x + i), uint16_t(near.y + j), q.z};
                }
            }
        }
        // Contacts live in survey metres. Expand by one grid diagonal
        // so every triangle under the footprint respects its tolerance.
        auto protect = [&](F4 axis, float radius, float tolerance) {
            float x0 = (axis.x - lattice.x) / lattice.z - near.x,
                  y0 = (axis.y - lattice.y) / lattice.z - near.y;
            float x1 = (axis.z - lattice.x) / lattice.z - near.x,
                  y1 = (axis.w - lattice.y) / lattice.z - near.y;
            float reach = radius / lattice.z + std::sqrt(2.001f);
            auto in = [&](float a) { return a > reach && a < width - reach; };
            if (!(radius >= 0.) || !(tolerance >= 0.) || !in(x0) || !in(x1) || !in(y0) || !in(y1)) {
                throw std::invalid_argument("Surface contact outside fine lattice");
            }
            float dx = x1 - x0, dy = y1 - y0, len2 = std::max(1e-10f, dx * dx + dy * dy);
            for (int j = int(std::min(y0, y1) - reach); j <= int(std::max(y0, y1) + reach); ++j) {
                for (int i = int(std::min(x0, x1) - reach); i <= int(std::max(x0, x1) + reach);
                     ++i) {
                    float t = std::clamp(((i - x0) * dx + (j - y0) * dy) / len2, 0.f, 1.f);
                    float u = i - x0 - t * dx, v = j - y0 - t * dy;
                    if (u * u + v * v <= reach * reach) {
                        auto &contact = fine.samples[j * fine.row + i];
                        if (tolerance == 0.f) {
                            contact.error = INFINITY;
                        } else {
                            contact.tolerance = std::min(tolerance, contact.tolerance);
                        }
                    }
                }
            }
        };
        for (auto seam : seams) {
            protect(seam, 0., 0.);
        }
        for (auto band : inner.bands) {
            protect(band.axis, band.radius, band.tolerance);
        }
        fine.generate();
        if (render) {
            fine.alternates(levels);
        }
    }
    far = {0, 0, outer.side * stride, stride, uint32_t(patches.size())};
    {
        Builder coarse{*this, far, false};
        for (int j = 0; j <= outer.side; ++j) {
            for (int i = 0; i <= outer.side; ++i) {
                int node = j * coarse.row + i;
                auto &q = coarse.samples[node];
                int a = i * stride - near.x, b = j * stride - near.y;
                int edge = std::min({a, b, width - a, width - b});
                q.z = outer.sample(lattice.x + i * outer.pitch, lattice.y + j * outer.pitch);
                // Grow the vertical error budget outside the detailed survey,
                // bounded for flights that leave the central area.
                q.tolerance =
                    std::min(5.f, precision * 4.f + std::max(0, -edge) * lattice.z * .00046f);
                if (edge == 0) {
                    q.error = 1;
                    q.address = coarse.perimeter(b * (width + 1) + a);
                }
            }
        }
        coarse.generate();
        if (render) {
            coarse.alternates(levels);
        }
    }
    if (render) {
        size_t n = indices.size();
        for (auto &v : levels) {
            n += v.size();
        }
        render->clear();
        render->reserve(n);
        render->insert(render->end(), indices.begin(), indices.end());
        for (int level = 0; level < reductions; ++level) {
            uint32_t base = render->size();
            for (auto &p : patches) {
                auto &r = p.alternate[level];
                if (r.end) {
                    r.first += base;
                    r.end += base;
                }
            }
            render->insert(render->end(), levels[level].begin(), levels[level].end());
        }
    }
    // RTIN emits neighbouring faces together in depth-first order. Reuse
    // that order for a compact contact index. A group can cross a page
    // boundary, so intersect its candidate range with the page at query time.
    bounds.clear();
    bounds.reserve((indices.size() + block - 1) / block);
    for (uint32_t first = 0; first < indices.size(); first += block) {
        Bounds box{UINT16_MAX, UINT16_MAX, 0, 0};
        auto end = std::min(first + block, uint32_t(indices.size()));
        for (uint32_t k = first; k < end; ++k) {
            const auto v = vertices[indices[k]];
            box.x0 = std::min(box.x0, v.x);
            box.y0 = std::min(box.y0, v.y);
            box.x1 = std::max(box.x1, v.x);
            box.y1 = std::max(box.y1, v.y);
        }
        bounds.push_back(box);
    }
}

HeightMesh::Packed HeightMesh::pack(std::span<const uint32_t> render) {
    static_assert(sizeof(Packed::Entry) == 8 && sizeof(Vertex) == 8);
    if (render.size() < indices.size() || patches.size() > 32768) {
        throw std::runtime_error("Invalid terrain draw stream");
    }
    Packed data;
    data.directory.reserve(patches.size());
    data.vertices.reserve(vertices.size() + vertices.size() / 16);
    data.indices.resize((render.size() + 1) & ~size_t(1));
    std::vector<uint32_t> mapped(vertices.size(), UINT32_MAX);
    uint32_t base = 0;
    for (auto &patch : patches) {
        if (patch.end - patch.first > 65536) {
            throw std::runtime_error("Oversize terrain page");
        }
        // New vertices enter the dictionary in triangle traversal order.
        // If a page straddles the boundary, restart it as one piece.
        auto append = [&] {
            for (uint32_t i = patch.first; i < patch.end; ++i) {
                auto k = indices[i];
                auto &address = mapped[k];
                if (address < base || address == UINT32_MAX) {
                    address = data.vertices.size();
                    if (address - base > UINT16_MAX) {
                        return false;
                    }
                    data.vertices.push_back(vertices[k]);
                }
                data.indices[i] = uint16_t(address - base);
            }
            return true;
        };
        uint32_t start = data.vertices.size();
        if (!append()) {
            for (uint32_t i = patch.first; i < patch.end; ++i) {
                mapped[indices[i]] = UINT32_MAX;
            }
            data.vertices.resize(start);
            base = start;
            if (!append()) {
                throw std::runtime_error("Oversize terrain vertex set");
            }
        }
        patch.vertexBase = base;
        data.directory.push_back({uint32_t(indexOffset() / 2) + patch.first, base});
        for (auto &r : patch.alternate) {
            if (r.end > render.size()) {
                throw std::runtime_error("Missing alternate indices");
            }
            for (uint32_t i = r.first; i < r.end; ++i) {
                uint32_t local = mapped[render[i]] - base;
                if (local > UINT16_MAX) {
                    throw std::runtime_error("Unknown alternate vertex");
                }
                data.indices[i] = uint16_t(local);
            }
        }
    }
    return data;
}

double HeightMesh::height(double x, double y) const {
    if (patches.empty()) {
        return -INFINITY;
    }
    x = (x - lattice.x) / lattice.z;
    y = (y - lattice.y) / lattice.z;
    if (!(x >= 0 && y >= 0 && x <= far.width && y <= far.width)) {
        return -INFINITY;
    }
    bool detail =
        x >= near.x && y >= near.y && x <= near.x + near.width && y <= near.y + near.width;
    const auto &r = detail ? near : far;
    int step = r.stride * page, n = r.width / step;
    int i = std::min(int(x - r.x) / step, n - 1), j = std::min(int(y - r.y) / step, n - 1);
    auto &tile = patches[r.first + n * j + i];
    for (uint32_t first = tile.first / block * block; first < tile.end; first += block) {
        const auto box = bounds[first / block];
        if (x < box.x0 || y < box.y0 || x > box.x1 || y > box.y1) {
            continue;
        }
        uint32_t end = std::min(first + block, tile.end);
        for (uint32_t k = std::max(tile.first, first); k < end; k += 3) {
            auto a = vertices[indices[k]], b = vertices[indices[k + 1]],
                 c = vertices[indices[k + 2]];
            if (x < std::min({a.x, b.x, c.x}) || x > std::max({a.x, b.x, c.x}) ||
                y < std::min({a.y, b.y, c.y}) || y > std::max({a.y, b.y, c.y})) {
                continue;
            }
            double bx = b.x - a.x, by = b.y - a.y, cx = c.x - a.x, cy = c.y - a.y;
            double den = bx * cy - cx * by;
            double u = ((x - a.x) * cy - (y - a.y) * cx) / den;
            double v = (bx * (y - a.y) - by * (x - a.x)) / den;
            if (u >= -1e-10 && v >= -1e-10 && u + v <= 1. + 1e-10) {
                return a.z + u * (b.z - a.z) + v * (c.z - a.z);
            }
        }
    }
    return -INFINITY;
}
} // namespace fly
