#pragma once
#include "contact.cliff.mesh.hpp"
#include <cstring>

namespace fly::contact::cliff {
// A level-five strip has 1,024 triangles. Divide the barycentric lattice
// into sixteen smaller triangles so a ray need only touch a few of them.
struct Tile {
    static constexpr int n = 8;
    static constexpr int count = Strip::n / n;
    int x, y, step;

    Node at(const Strip &s, int i, int j) const { return s.at(x + i * step, y + j * step); }

    static constexpr auto list() {
        std::array<Tile, count * count> tiles{};
        int k = 0;
        for (int j = 0; j < count; ++j) {
            for (int i = 0; i + j < count; ++i) {
                tiles[k++] = {n * i, n * j, 1};
                if (i + j + 1 < count) {
                    tiles[k++] = {n * (i + 1), n * (j + 1), -1};
                }
            }
        }
        return tiles;
    }
};

inline constexpr auto tiles = Tile::list();

struct Group {
    uint64_t key{}, stamp{}, used{};
    Strip strip;
    Bounds extent;
    std::array<Bounds, tiles.size()> child;
    bool divided{};

    void partition(const Limits &limits, V3 offset, V3 gain) {
        // The only non-affine interpolation is along a pinned edge.
        // Fall back to the full extent there until actual samples exist.
        bool snap = (strip.a.w == 0.) + (strip.b.w == 0.) + (strip.c.w == 0.) >= 2;
        for (size_t i = 0; i < tiles.size(); ++i) {
            auto t = tiles[i];
            Strip s{t.at(strip, 0, 0), t.at(strip, t.n, 0), t.at(strip, 0, t.n)};
            child[i] = snap ? extent : s.bound(limits, offset, gain);
        }
        divided = true;
    }
};

struct Mesh {
    uint64_t key{}, used{};
    static constexpr int n = Tile::n;
    V3 vertices[(n + 1) * (n + 2) / 2];

    Bounds build(const joint::Exposure &map, V3 offset, Tile t, const Strip &s) {
        int k = 0;
        Bounds box;
        for (int j = 0; j <= n; ++j) {
            for (int i = 0; i + j <= n; ++i) {
                auto p = t.at(s, i, j);
                auto v = p.w > 0. ? offset + joint::move(*map.charts, p.p - offset, map.gain * p.w)
                                  : p.p;
                if (k == 0) {
                    box = {v, v};
                }
                include(box, v);
                vertices[k++] = v;
            }
        }
        return box;
    }

    template <class Visitor> void visit(Visitor &v) const {
        auto row = vertices;
        for (int j = 0; j < n; ++j) {
            auto next = row + n + 1 - j;
            for (int i = 0; i + j < n; ++i) {
                v.face({row[i], row[i + 1], next[i]});
                if (i + j + 1 < n) {
                    v.face({row[i + 1], next[i + 1], next[i]});
                }
            }
            row = next;
        }
    }
};

// Fixed memory, per physics thread. Keys are local to one immutable
// survey and chart. Also compare the generating strip so new survey
// heights and weights cannot inherit bounds from a previous mesh.
struct Cache {
    std::weak_ptr<const joint::Exposure> owner;
    const joint::Charts *charts;
    V3 gain;
    Limits limits;
    uint64_t tick{};
    std::array<Group, 1024> groups;
    std::array<Mesh, 512> meshes;

    explicit Cache(const std::shared_ptr<const joint::Exposure> &p)
        : owner(p), charts(p->charts), gain(p->gain), limits(*charts) {}

    static Cache &get(const std::shared_ptr<const joint::Exposure> &p) {
        thread_local std::unique_ptr<Cache> storage;
        if (!storage || storage->owner.owner_before(p) || p.owner_before(storage->owner) ||
            storage->charts != p->charts || norm2(storage->gain - p->gain) != 0.) {
            storage = std::make_unique<Cache>(p);
        }
        return *storage;
    }

    template <class T, size_t N> T &slot(std::array<T, N> &pool, uint64_t key) {
        static_assert(std::has_single_bit(N));
        auto hash = (key * 0x9e3779b97f4a7c15ull) >> (64 - std::countr_zero(N));
        auto first = pool.data() + (hash & ~3u);
        auto pick = first;
        for (auto p = first; p < first + 4; ++p) {
            if (p->key == key) {
                pick = p;
                break;
            }
            if (p->used < pick->used) {
                pick = p;
            }
        }
        pick->used = ++tick;
        return *pick;
    }

    template <class Visitor>
    void visit(const joint::Exposure &map, V3 offset, uint64_t key, const Strip &s, Visitor &v) {
        auto &g = slot(groups, key);
        if (!g.stamp || g.key != key || std::memcmp(&g.strip, &s, sizeof(s)) != 0) {
            g.key = key;
            g.stamp = tick;
            g.strip = s;
            g.divided = false;
            g.extent = s.bound(limits, offset, gain);
        }
        if (!v.accept(g.extent)) {
            return;
        }
        if (!g.divided) {
            g.partition(limits, offset, gain);
        }
        for (size_t k = 0; k < tiles.size(); ++k) {
            auto &box = g.child[k];
            if (!v.accept(box)) {
                continue;
            }
            auto id = g.stamp * tiles.size() + k;
            auto &m = slot(meshes, id);
            if (m.key != id) {
                m.key = id;
                box = m.build(map, offset, tiles[k], s);
            }
            if (v.begin(box)) {
                m.visit(v);
            }
        }
    }
};

template <class Visitor>
void visit(const Terrain &field, ContactSurface surface, Bounds query, Visitor &v) {
    auto &map = *surface.lakes->cliffs;
    auto &cache = Cache::get(surface.lakes->cliffs);
    double pad = reach(map);
    auto cells = Footprint::cover<cuts>(field, expand(query, pad));
    VertexCache detail(field, surface);
    for (int y = cells.y0; y < cells.y1; ++y) {
        for (int x = cells.x0; x < cells.x1; ++x) {
            int u = x % patchCells, w = y % patchCells;
            auto mask = map.at((x - u) / cuts, (y - w) / cuts);
            double a = mask.weight(u, w), b = mask.weight(u + 1, w);
            double c = mask.weight(u + 1, w + 1), d = mask.weight(u, w + 1);
            double x0 = x * spacing, y0 = y * spacing;
            double x1 = x0 + spacing, y1 = y0 + spacing;
            double r = std::max({a, b, c, d}) * pad + cushion;
            if (x1 + r < query.low.x || y1 + r < query.low.y || x0 - r > query.high.x ||
                y0 - r > query.high.y) {
                continue;
            }
            auto p = field.values.data() + y / cuts * field.width + x / cuts;
            double low = altitude(std::min({p[0], p[1], p[field.width], p[field.width + 1]}));
            double high = altitude(std::max({p[0], p[1], p[field.width], p[field.width + 1]}));
            if (high < query.low.z || low > query.high.z) {
                continue;
            }
            auto cell = Patch(field, x / cuts, y / cuts).cell(x % cuts, y % cuts, detail);
            Node sw{{x0, y0, cell.sw}, a}, se{{x1, y0, cell.se}, b};
            Node ne{{x1, y1, cell.ne}, c}, nw{{x0, y1, cell.nw}, d};
            V3 offset{(x / (gridSide * cuts) + .5) * regionWidth,
                      (y / (gridSide * cuts) + .5) * regionWidth};
            uint64_t id = (uint64_t(y) * 65536 + x) * 512;
            auto emit = [&](Strip s) {
                ++id;
                if (s.a.w + s.b.w + s.c.w == 0.) {
                    Triangle t{s.a.p, s.b.p, s.c.p};
                    if (v.begin(bounds(t))) {
                        v.face(t);
                    }
                } else if (std::min({s.a.p.z, s.b.p.z, s.c.p.z}) <= query.high.z &&
                           std::max({s.a.p.z, s.b.p.z, s.c.p.z}) >= query.low.z) {
                    cache.visit(map, offset, id, s, v);
                }
            };
            split(sw, se, ne, emit);
            split(sw, ne, nw, emit);
        }
    }
}
} // namespace fly::contact::cliff
