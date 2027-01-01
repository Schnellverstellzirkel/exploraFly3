#pragma once
#include "world.hpp"
#include <bit>

namespace fly::ledge {
using namespace contact;
using namespace contact::cliff;

// Reproduce strips.comp and strips.vert in doubles at the requested
// pixel pitch. Extend the same selection around the frustum to retain
// off-screen casters. This mesh is only for evaluating renderer output.
struct Projected {
    const World &world;
    const joint::Exposure &map;
    V3 eye;
    double density, clearance, angle, reach;
    static constexpr V3 origin{.5 * regionWidth, .5 * regionWidth};

    // Bounded caches are local to one view. Querying the same triangle
    // twice must give identical coordinates for exact source rejection.
    struct PieceBound {
        Strip strip;
        Bounds box;
        bool active;
    };
    struct Square {
        uint64_t id{};
        Node a, b, c, d;
        Bounds box;
        std::vector<PieceBound> pieces;
    };
    struct Part {
        uint64_t id{};
        Bounds box;
        int n{};
        std::array<V3, (Strip::n + 1) * (Strip::n + 2) / 2> points;

        template <class Visitor> void visit(Visitor &v) const {
            auto row = points.data();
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
    std::unique_ptr<Limits> limits;
    static constexpr int squareBits = 13, partBits = 10;
    std::vector<Square> squares;
    std::vector<Part> parts;
    std::vector<uint16_t> steps;

    Projected(const World &w, const Camera &camera, int width, int height, double floor, double pitch)
        : world(w), map(*w.guard.cliffs), eye(camera.eye - w.field.origin),
          angle(pitch * 2. * std::tan(.5 * camera.verticalFov) / height),
          reach(cliff::reach(map)), limits(std::make_unique<Limits>(w.charts)),
          squares(1 << squareBits), parts(1 << partBits), steps(leaves * leaves) {
        if (!(pitch >= 2. && pitch <= 64.)) {
            throw std::invalid_argument("Invalid outcrop pixel pitch");
        }
        Tiles tiles;
        tiles.build(w.field);
        std::vector<fly::Patch> patches(maxPatches);
        MeshLimits selected;
        tiles.select(w.field, camera, double(width) / height, viewDensity(camera, height, floor),
                     tiles.clearance2(w.field, camera.eye), patches, true, &selected, 12.);
        density = selected.density;
        clearance = std::sqrt(selected.clearanceSquared);
    }

    static double smooth(double a, double b, double x) {
        double t = std::clamp((x - a) / (b - a), 0., 1.);
        return t * t * (3. - 2. * t);
    }

    // Climb until the first parent that the normal tile selector splits.
    int step(int x, int y) {
        auto &s = steps[x / patchCells + (y / patchCells) * leaves];
        if (!s) {
            s = 1;
            while (s < leaves) {
                int count = 2 * s * patchCells;
                auto delta = [&](double p, int i) {
                    double a = (i / count) * count * spacing;
                    return std::max({0., a - p, p - (a + count * spacing)});
                };
                double d = std::hypot(delta(eye.x, x), delta(eye.y, y));
                if (std::max(d, clearance) < s * spacing * density) {
                    break;
                }
                s *= 2;
            }
        }
        return s;
    }

    // Grid coordinates are in units of 2.5 m. The low bit in the
    // selected lattice identifies each vertex that collapses. Exposure
    // reaches zero at .71 of the patch range, before collapse starts.
    Node node(int x, int y, int s) const {
        auto d = std::max(clearance, std::hypot(x * spacing - eye.x, y * spacing - eye.y));
        double end = s * spacing * density;
        double morph = smooth(.75, .9998, d / end);
        double u = (x - (x & s) * morph) / cuts, v = (y - (y & s) * morph) / cuts;
        V3 p{u * gridStep, v * gridStep};
        auto &t = world.field;
        if (s >= cuts) {
            auto q = t.origin + p;
            p.z = t.elevation(q.x, q.y);
        } else {
            int i = std::min(int(u), t.width - 2), j = std::min(int(v), t.height - 2);
            p.z = read(t, i, j, {&world.guard}).sample(u - i, v - j);
        }
        double w = 0.;
        if (s == 1 && d < .71 * end) {
            int i = x % patchCells, j = y % patchCells;
            double mask = map.at((x - i) / cuts, (y - j) / cuts).weight(i, j);
            w = mask * (1. - smooth(.53, .71, std::max(d, length(p - eye)) / end));
        }
        return {p, w};
    }

    int level(double distance) const {
        double factor = spacing / std::max(.0001, angle * distance);
        return std::clamp(int(std::ceil(std::log2(factor))), 0, 5);
    }

    // Round edge samples to the resolution shared with the neighbour.
    // In the interior, morph each new sample to its parent midpoint.
    V3 vertex(const Strip &t, int i, int j) const {
        constexpr int n = Strip::n;
        int u = n - i - j;
        if (!i || !j || !u) {
            auto a = !u ? t.b : t.a, b = !j ? t.b : t.c;
            int k = !j ? i : j;
            if (k > 0 && k < n) {
                int l = (a.w || b.w) ? level(length(.5 * (a.p + b.p) - eye)) : 0;
                int pitch = n >> l;
                k = (k + (pitch >> 1)) & -pitch;
                if (!j) {
                    i = k;
                } else {
                    j = k;
                }
                if (!u) {
                    i = n - j;
                }
            }
        }
        auto deform = [&](Node q) {
            return q.w > 0. ? origin + joint::move(world.charts, q.p - origin, map.gain * q.w) : q.p;
        };
        auto q = t.at(i, j);
        auto p = deform(q);
        int bit = std::countr_zero(unsigned(i | j | n));
        if (bit < 5 && q.w > 0.) {
            double r = length(q.p - eye) * angle * (16 >> bit) / spacing;
            if (r > .72) {
                double x = double(i & (1 << bit)) / n, y = double(j & (1 << bit)) / n;
                auto delta = x * (t.b.p - t.a.p) - y * (t.c.p - t.a.p);
                double dw = x * (t.b.w - t.a.w) - y * (t.c.w - t.a.w);
                auto old = .5 * (deform({q.p + delta, q.w + dw}) + deform({q.p - delta, q.w - dw}));
                p += (old - p) * smooth(.72, 1., r);
            }
        }
        return p;
    }

    void build(Part &p, const Strip &s) const {
        auto centre = (s.a.p + s.b.p + s.c.p) / 3.;
        double dz = std::max({std::abs(centre.z - s.a.p.z), std::abs(centre.z - s.b.p.z),
                              std::abs(centre.z - s.c.p.z)});
        double d = std::max(.1, length(centre - eye) - std::sqrt(12.5 + dz * dz));
        p.n = 1 << level(d);
        int step = Strip::n / p.n, k = 0;
        for (int j = 0; j <= p.n; ++j) {
            for (int i = 0; i + j <= p.n; ++i) {
                auto v = vertex(s, i * step, j * step);
                if (!k) {
                    p.box = {v, v};
                }
                include(p.box, v);
                p.points[k++] = v;
            }
        }
    }

    void prepare(Square &a) const {
        auto emit = [&](Strip t) {
            bool active = t.a.w + t.b.w + t.c.w > 0.;
            auto b = active ? t.bound(*limits, origin, map.gain) : bounds({t.a.p, t.b.p, t.c.p});
            if (a.pieces.empty()) {
                a.box = b;
            } else {
                include(a.box, b.low);
                include(a.box, b.high);
            }
            a.pieces.push_back({t, b, active});
        };
        split(a.a, a.b, a.c, emit);
        split(a.a, a.c, a.d, emit);
    }

    // A selected cell can reach back by one grid interval at a morph.
    // The parent split bounds that interval by 2 * distance / density.
    double padding(Bounds q) const {
        auto x = std::max(std::abs(q.low.x - eye.x), std::abs(q.high.x - eye.x));
        auto y = std::max(std::abs(q.low.y - eye.y), std::abs(q.high.y - eye.y));
        return reach + 2. * std::max(clearance, std::hypot(x, y)) / density;
    }

    template <class Visitor> void visit(Bounds q, Visitor &v) {
        auto cells = Footprint::cover<cuts>(world.field, expand(q, padding(q)));
        for (int y = cells.y0; y < cells.y1; ++y) {
            for (int x = cells.x0; x < cells.x1; ++x) {
                int s = step(x, y);
                if (x % s || y % s || x + s > (gridSide - 1) * cuts ||
                    y + s > (gridSide - 1) * cuts) {
                    continue;
                }
                uint64_t id = 1 + x + uint64_t(y) * gridSide * cuts;
                auto &a = squares[(id * 0x9e3779b97f4a7c15ull) >> (64 - squareBits)];
                if (a.id != id) {
                    a.id = id;
                    a.pieces.clear();
                    a.a = node(x, y, s);
                    a.b = node(x + s, y, s);
                    a.c = node(x + s, y + s, s);
                    a.d = node(x, y + s, s);
                    a.box = bounds({a.a.p, a.b.p, a.c.p});
                    include(a.box, a.d.p);
                    a.box = expand(a.box, reach * std::max({a.a.w, a.b.w, a.c.w, a.d.w}));
                }
                if (!overlaps(q, a.box) || !v.accept(a.box)) {
                    continue;
                }
                if (a.pieces.empty()) {
                    prepare(a);
                }
                id *= 512;
                for (auto &piece : a.pieces) {
                    ++id;
                    if (!overlaps(q, piece.box) || !v.accept(piece.box)) {
                        continue;
                    }
                    auto &t = piece.strip;
                    if (!piece.active) {
                        v.face({t.a.p, t.b.p, t.c.p});
                        continue;
                    }
                    auto &p = parts[(id * 0x9e3779b97f4a7c15ull) >> (64 - partBits)];
                    if (p.id != id) {
                        p.id = id;
                        build(p, t);
                        piece.box = p.box;
                    }
                    if (overlaps(q, p.box) && v.accept(p.box)) {
                        p.visit(v);
                    }
                }
            }
        }
    }
};
} // namespace fly::ledge
