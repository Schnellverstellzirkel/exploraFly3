#include "contact.hpp"
#include "contact.arc.hpp"
#include "contact.cliff.hpp"
#include "contact.detail.hpp"
#include "contact.cull.hpp"
#include "contact.plane.hpp"
#include "shoreflora_trace.hpp"

namespace fly::contact {
namespace {
// Keep only one component's endpoints live. Plain storage avoids clearing
// unused slots on every query. Every slot read has both endpoints.
struct Endpoints {
    double ax, ay, az, bx, by, bz;

    V3 start() const { return {ax, ay, az}; }

    V3 end() const { return {bx, by, bz}; }

    Endpoints section(Interval times) const {
        V3 v = end() - start();
        V3 a = start() + v * times.low, b = start() + v * times.high;
        return {a.x, a.y, a.z, b.x, b.y, b.z};
    }
};

// Bits 0–3 reject the whole square, 4–5 its lower triangle and 6–7
// its upper triangle. A bit is set only when the vertex stays outside
// that half-space for the whole interval, including rotation error.
struct Square {
    Facet lower, upper;
    double pad, lowGap, highGap;

    Square(int i, int j, Cell cell, double e)
        : lower(i * spacing, j * spacing, cell, false), upper(i * spacing, j * spacing, cell, true),
          pad(e) {
        auto clearance = [&](Wedge w) { return e * (1. + std::abs(w.gx) + std::abs(w.gy)); };
        lowGap = clearance(lower.wedge);
        highGap = clearance(upper.wedge);
    }

    uint8_t outside(const Endpoints &v) const {
        V3 a = v.start() - lower.origin, b = v.end() - lower.origin;
        unsigned sides = (std::max(a.x, b.x) < -pad) | ((std::min(a.x, b.x) > spacing + pad) << 1) |
                         ((std::max(a.y, b.y) < -pad) << 2) |
                         ((std::min(a.y, b.y) > spacing + pad) << 3);
        double p = a.y - a.x, q = b.y - b.x;
        sides |= (std::min(p, q) > 2 * pad) << 4;
        sides |= (std::max(p, q) < -2 * pad) << 6;
        auto above = [](Wedge w, V3 from, V3 to, double gap) {
            return std::min(w.clearance(from), w.clearance(to)) > gap;
        };
        sides |= above(lower.wedge, a, b, lowGap) << 5;
        sides |= above(upper.wedge, upper.orient(a), upper.orient(b), highGap) << 7;
        return uint8_t(sides);
    }
};

struct Trace {
    const Terrain &field;
    const Airframe &before, &after;
    V3 origin, travel;
    ContactSurface surface;
    Witness hit{};

    void terrain(const Hull &h, const Motion &m, const Segment &s, Bounds bounds,
                 const VertexCache &detail) {
        auto range = Footprint::cover<cuts>(field, bounds);
        const Piece &piece = m.piece;
        const Vertex *points = h.vertices.data() + piece.vertexStart;
        Endpoints paths[Hull::pieceLimit];
        uint8_t outside[Hull::pieceLimit];
        bool ready = false;
        Window window;
        double pad = m.pad(s.duration());
        // Visit the approach side first to establish an early time bound.
        int dx = travel.x < 0 ? -1 : 1, dy = travel.y < 0 ? -1 : 1;
        int firstX = dx > 0 ? range.x0 : range.x1 - 1, lastX = dx > 0 ? range.x1 : range.x0 - 1;
        int firstY = dy > 0 ? range.y0 : range.y1 - 1, lastY = dy > 0 ? range.y1 : range.y0 - 1;
        for (int y = firstY; y != lastY; y += dy) {
            for (int x = firstX; x != lastX; x += dx) {
                auto cell = Patch(field, x / cuts, y / cuts).cell(x % cuts, y % cuts, detail);
                double high = std::max({cell.sw, cell.se, cell.nw, cell.ne});
                if (high <= 0. || high < bounds.low.z) {
                    continue;
                }
                double left = x * spacing, bottom = y * spacing;
                high = ceiling(cell, bounds, left, bottom);
                if (high < bounds.low.z) {
                    continue;
                }
                if (!ready) {
                    for (int i = 0; i < piece.count; ++i) {
                        auto v = points[i].position();
                        V3 a = s.a(m.local(v, s.start)), b = s.b(m.local(v, s.end));
                        window.a.include(a);
                        window.b.include(b);
                        paths[i] = {a.x, a.y, a.z, b.x, b.y, b.z};
                    }
                    ready = true;
                }
                Interval times;
                if (hit.time < s.end) {
                    times.high = (hit.time - s.start) / s.duration();
                }
                if (!window.clip(times, left, bottom, high, pad)) {
                    continue;
                }
                Square square(x, y, cell, pad);
                unsigned common = 255;
                auto classify = [&](bool clipped) {
                    for (int i = 0; i < piece.count; ++i) {
                        outside[i] = square.outside(clipped ? paths[i].section(times) : paths[i]);
                        common &= outside[i];
                    }
                };
                if (times.low > 0. || times.high < 1.) {
                    classify(true);
                } else {
                    classify(false);
                }
                constexpr unsigned lower = 0x3f, upper = 0xcf;
                if ((common & lower) && (common & upper)) {
                    continue;
                }
                for (int i = 0; i < piece.faces; ++i) {
                    auto f = h.faces[piece.faceStart + i];
                    unsigned reject = outside[f.a] & outside[f.b] & outside[f.c];
                    if ((reject & lower) && (reject & upper)) {
                        continue;
                    }
                    Triangle a{paths[f.a].start(), paths[f.b].start(), paths[f.c].start()};
                    Triangle b{paths[f.a].end(), paths[f.b].end(), paths[f.c].end()};
                    Triangle fixed{points[f.a].position(), points[f.b].position(),
                                   points[f.c].position()};
                    auto test = [&](const Facet &facet) {
                        Cast{m, fixed, facet}.visit(s.start, s.end, facet.local(a), facet.local(b),
                                                    hit);
                    };
                    if (!(reject & lower)) {
                        test(square.lower);
                    }
                    if (!(reject & upper)) {
                        test(square.upper);
                    }
                    if (hit.time <= s.start) {
                        return;
                    }
                }
            }
        }
    }

    void near(double start, double end, Relief region) {
        const auto &h = shell();
        Body body(before, after, origin);
        auto s = body.segment(start, end);
        if (body.sweep(h, s).low.z > region.high) {
            return;
        }
        VertexCache detail(field, surface);
        for (int i = 0; i < h.pieceCount; ++i) {
            const Piece &piece = h.pieces[i];
            if (hit.time < s.end) {
                s.end = hit.time;
                s.b = body.at(s.end);
            }
            Motion m(body, piece);
            Segment local = m.segment(s);
            Bounds b = m.sweep(local);
            if (b.low.z > region.high) {
                continue;
            }
            Relief floor = region.flat ? region : relief(field, b);
            if (b.low.z > floor.high) {
                continue;
            }
            if (!floor.flat) {
                terrain(h, m, local, b, detail);
            }
            double z = floor.flat ? floor.high : 0.;
            if (b.low.z <= z && start < hit.time) {
                plane::sweep(m, local, h.vertices.data() + piece.vertexStart, z, hit);
            }
            if (hit.time <= start) {
                break;
            }
        }
    }

    // Ordinary 240 Hz motion fits one box. Subdivide long horizontal
    // sweeps in time order, limiting work to a strip through the atlas.
    void path(double start, double end, V3 a, V3 b) {
        auto box = Bounds::sweep(a, b, Hull::radius + cushion);
        if (box.low.z > altitude(UINT16_MAX) + 2 * shore::blockRadius) {
            return;
        }
        if (std::max(std::abs(a.x - b.x), std::abs(a.y - b.y)) > 2 * gridStep &&
            Footprint::cover(field, box)) {
            double mid = .5 * (start + end);
            V3 centre = origin + travel * mid;
            path(start, mid, a, centre);
            if (hit.time > mid) {
                path(mid, end, centre, b);
            }
            return;
        }
        auto cliffs = cliff::enabled(surface);
        if (cliffs && cliff::nearby(field, *cliffs, box)) {
            Body body(before, after, origin);
            cliff::sweep(field, surface, body, body.segment(start, end), hit);
        } else {
            auto region = relief(field, box);
            if (box.low.z <= region.high) {
                near(start, end, region);
            }
        }
        auto chart = shore::chartFor(surface);
        if (chart && start < hit.time) {
            Body body(before, after, origin);
            shoreSweep(*chart, box, body, body.segment(start, std::min(end, hit.time)), hit);
        }
    }
};
} // namespace
} // namespace fly::contact

namespace fly {
Impact sweepTerrain(const Terrain &field, const Airframe &before, const Airframe &after,
                    ContactSurface surface) {
    Point base{field.origin.x, field.origin.y, 0.};
    V3 origin = before.location - base;
    contact::Trace trace{field, before, after, origin, after.location - before.location, surface};
    trace.path(0., 1., origin, after.location - base);
    auto hit = trace.hit;
    if (hit.time > 1.) {
        return {};
    }
    return {hit.time, base + hit.point, hit.normal};
}

double contactHeight(const Terrain &field, Point point, ContactSurface surface) {
    if (!surface.detailed) {
        return contact::ground(field, point);
    }
    double x = (point.x - field.origin.x) / gridStep, y = (point.y - field.origin.y) / gridStep;
    if (!(x >= 0. && y >= 0. && x < field.width - 1 && y < field.height - 1)) {
        return 0.;
    }
    int i = int(x), j = int(y);
    auto p = field.values.data() + j * field.width + i;
    double z = 0.;
    auto cliffs = contact::cliff::enabled(surface);
    auto q = point - field.origin;
    if (cliffs && contact::cliff::nearby(field, *cliffs, {q, q})) {
        z = contact::cliff::height(field, surface, q);
    } else if (x == i && y == j) {
        z = std::max(0., altitude(*p));
    } else if (altitude(std::max({p[0], p[1], p[field.width], p[field.width + 1]})) > 0.) {
        auto source = contact::read(field, i, j, surface);
        z = std::max(0., source.ground(x - i, y - j, 1. / contact::cuts).height);
    }
    if (auto chart = shore::chartFor(surface)) {
        z = std::max(z, shore::height(*chart, point - field.origin));
    }
    return z;
}
} // namespace fly
