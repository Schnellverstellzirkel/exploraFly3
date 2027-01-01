#include "contact.cliff.grid.hpp"
#include "contact.cliff.cast.hpp"
#include "contact.plane.hpp"

namespace fly::contact::cliff {
namespace {
// A vertical line can cross more than one surface. At an upward
// crossing it leaves solid rock. A downward crossing is a ceiling.
struct Column {
    V3 p;
    Bounds query;
    double floor{}, top{}, next = altitude(UINT16_MAX) + 1.;
    V3 normal{};

    explicit Column(V3 q) : p(q), query(Bounds::sweep(q, q, cushion)) {
        query.low.z = 0.;
        query.high.z = altitude(UINT16_MAX);
    }

    bool accept(Bounds b) const { return overlaps(query, b); }
    bool begin(Bounds b) const { return accept(b); }

    void face(Triangle t) {
        V3 a = t.a - p, b = t.b - p, c = t.c - p;
        double x = b.x * c.y - b.y * c.x;
        double y = c.x * a.y - c.y * a.x;
        double z = a.x * b.y - a.y * b.x;
        if (std::min({x, y, z}) < -1.e-13 && std::max({x, y, z}) > 1.e-13) {
            return;
        }
        double d = x + y + z;
        if (std::abs(d) < 1.e-16) {
            return;
        }
        double h = (x * t.a.z + y * t.b.z + z * t.c.z) / d;
        top = std::max(top, h);
        if (h <= p.z + cushion) {
            floor = std::max(floor, h);
        } else if (h < next) {
            next = h;
            normal = unit(cross(b - a, c - a), zenith);
        }
    }
};

Column column(const Terrain &field, ContactSurface surface, V3 p) {
    Column c(p);
    visit(field, surface, c.query, c);
    return c;
}

struct Track {
    Motion motion;
    Segment segment;
    Bounds box;
    bool ready = false;

    Track(const Body &b, const Piece &p, const Segment &s)
        : motion(b, p), segment(motion.segment(s)), box(motion.sweep(segment)) {}
};

// Leave untouched paths and boxes uninitialised. Each component's
// vertices move once per candidate sweep, shared by every rock tile.
struct Path {
    double ax, ay, az, bx, by, bz;
    V3 from() const { return {ax, ay, az}; }
    V3 to() const { return {bx, by, bz}; }
};

struct FaceBox {
    double x0, y0, z0, x1, y1, z1;
    bool meets(Bounds b) const {
        return x0 <= b.high.x && y0 <= b.high.y && z0 <= b.high.z && x1 >= b.low.x &&
               y1 >= b.low.y && z1 >= b.low.z;
    }
};

struct Sweep {
    const Hull &h;
    Bounds query;
    Witness &hit;
    double start;
    std::optional<Track> tracks[std::tuple_size_v<decltype(h.pieces)>];
    Path paths[std::tuple_size_v<decltype(h.vertices)>];
    FaceBox boxes[std::tuple_size_v<decltype(h.faces)>];
    struct Pair {
        uint16_t track, face;
    };
    Pair candidates[std::tuple_size_v<decltype(h.faces)>];
    int count{}, selected{};

    Sweep(const Hull &hull, Bounds q, const Body &body, const Segment &s, Witness &w)
        : h(hull), query(q), hit(w), start(s.start) {
        for (int i = 0; i < h.pieceCount; ++i) {
            auto &t = tracks[count++].emplace(body, h.pieces[i], s);
            if (t.box.low.z <= 0.) {
                plane::sweep(t.motion, t.segment, h.vertices.data() + h.pieces[i].vertexStart, 0.,
                             hit);
            }
        }
    }

    void prepare(Track &t) {
        auto &m = t.motion;
        auto &p = m.piece;
        auto &s = t.segment;
        auto points = paths + p.vertexStart;
        for (int i = 0; i < p.count; ++i) {
            auto v = h.vertices[p.vertexStart + i].position();
            auto a = s.a(m.local(v, s.start)), b = s.b(m.local(v, s.end));
            points[i] = {a.x, a.y, a.z, b.x, b.y, b.z};
        }
        auto pad = m.pad(s.duration());
        for (int i = p.faceStart; i < p.faceStart + p.faces; ++i) {
            auto f = h.faces[i];
            auto box = Bounds::sweep(points[f.a].from(), points[f.a].to(), 0.);
            for (int j : {f.b, f.c}) {
                include(box, points[j].from());
                include(box, points[j].to());
            }
            boxes[i] = {box.low.x - pad, box.low.y - pad, box.low.z - pad, box.high.x + pad,
                        box.high.y + pad, box.high.z + pad};
        }
        t.ready = true;
    }

    bool accept(Bounds b) const {
        if (hit.time <= start || !overlaps(b, query)) {
            return false;
        }
        for (int k = 0; k < count; ++k) {
            if (overlaps(tracks[k]->box, b)) {
                return true;
            }
        }
        return false;
    }

    bool begin(Bounds b) {
        if (hit.time <= start || !overlaps(query, b)) {
            return false;
        }
        selected = 0;
        for (int k = 0; k < count; ++k) {
            auto &t = *tracks[k];
            if (!overlaps(t.box, b)) {
                continue;
            }
            if (!t.ready) {
                prepare(t);
            }
            auto &p = t.motion.piece;
            for (int j = p.faceStart; j < p.faceStart + p.faces; ++j) {
                if (boxes[j].meets(b)) {
                    candidates[selected++] = {uint16_t(k), uint16_t(j)};
                }
            }
        }
        return selected != 0;
    }

    void face(Triangle t) {
        auto b = bounds(t);
        Rock rock(t);
        if (norm2(rock.normal) < 1.e-28) {
            return;
        }
        for (int i = 0; i < selected && hit.time > start; ++i) {
            auto [k, j] = candidates[i];
            if (!boxes[j].meets(b)) {
                continue;
            }
            auto &track = *tracks[k];
            auto &s = track.segment;
            auto p = track.motion.piece.vertexStart;
            auto f = h.faces[j];
            auto x = paths + p;
            Triangle a{x[f.a].from(), x[f.b].from(), x[f.c].from()};
            Triangle end{x[f.a].to(), x[f.b].to(), x[f.c].to()};
            Triangle fixed{h.vertices[p + f.a].position(), h.vertices[p + f.b].position(),
                           h.vertices[p + f.c].position()};
            SweepFace{track.motion, fixed, rock}.visit(start, s.end, a + (-t.a), end + (-t.a), hit);
        }
    }
};
} // namespace

double height(const Terrain &field, ContactSurface surface, V3 p) {
    auto c = column(field, surface, p);
    return c.normal.z < 0. || std::abs(c.p.z - c.floor) < cushion ? c.floor : c.top;
}

void sweep(const Terrain &field, ContactSurface surface, const Body &body, const Segment &s,
           Witness &hit) {
    auto &hull = shell();
    auto box = body.sweep(hull, s);
    if (box.low.z > relief(field, expand(box, reach(*surface.lakes->cliffs))).high) {
        return;
    }
    // Finite triangles alone miss an aircraft spawned entirely inside
    // rock. The orientation of the first surface overhead settles this
    // without treating air under a shelf as solid.
    auto c = column(field, surface, s.a.origin);
    if (c.normal.z > 0.) {
        hit = {s.start, {c.p.x, c.p.y, c.next}, c.normal};
        return;
    }
    Sweep visitor(hull, box, body, s, hit);
    visit(field, surface, box, visitor);
}
} // namespace fly::contact::cliff
