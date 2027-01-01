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
        double d = x + y + z;
        double e = std::min(1.e-13, std::abs(d) * 1.e-8);
        if (std::abs(d) < 1.e-16 ||
            (std::min({x, y, z}) < -e && std::max({x, y, z}) > e)) {
            return;
        }
        double h = (x * t.a.z + y * t.b.z + z * t.c.z) / d;
        top = std::max(top, h);
        if (h <= p.z + cushion) {
            floor = std::max(floor, h);
            query.low.z = std::max(query.low.z, floor - cushion);
        } else if (h < next) {
            next = h;
            normal = unit(cross(b - a, c - a), zenith);
        }
    }
};

Column column(const Terrain &field, ContactSurface surface, V3 p, bool above = false) {
    Column c(p);
    if (above) {
        c.query.low.z = std::max(0., p.z);
    }
    // Visit the uphill side first. A valid floor tightens the lower
    // bound on all later strips, often skipping most of a tall wall.
    V3 order{};
    if (auto q = Footprint::cover(field, {p, p})) {
        auto z = field.values.data() + q.y0 * field.width + q.x0;
        order.x = z[0] - z[1] + z[field.width] - z[field.width + 1];
        order.y = z[0] + z[1] - z[field.width] - z[field.width + 1];
    }
    visit(field, surface, c.query, c, order);
    return c;
}

// Leave untouched paths and boxes uninitialised. Each component's
// vertices move once per candidate sweep, shared by every rock tile.
struct Path {
    double ax, ay, az, bx, by, bz;
    V3 from() const { return {ax, ay, az}; }
    V3 to() const { return {bx, by, bz}; }
};

// The minimum of the three vertex chords is concave. Its endpoint
// chord bounds the whole face from below, with the opposite relation
// for the maximum. Keep the same time interval on all three axes.
struct Axis {
    double lo, hi, dlo, dhi;

    bool clip(Interval &t, double low, double high) const {
        return t.clip(lo - high, dlo) && t.clip(low - hi, -dhi);
    }
};

struct FaceBox {
    Axis x, y, z;

    static FaceBox from(Bounds a, Bounds b, double pad) {
        auto axis = [&](double lo, double hi, double p, double q) {
            return Axis{lo - pad, hi + pad, p - lo, q - hi};
        };
        return {axis(a.low.x, a.high.x, b.low.x, b.high.x),
                axis(a.low.y, a.high.y, b.low.y, b.high.y),
                axis(a.low.z, a.high.z, b.low.z, b.high.z)};
    }

    bool clip(Interval &t, Bounds b) const {
        return x.clip(t, b.low.x, b.high.x) && y.clip(t, b.low.y, b.high.y) &&
               z.clip(t, b.low.z, b.high.z);
    }

    bool meets(Bounds b, double end) const {
        Interval t{0., end};
        return clip(t, b);
    }
};

// An oblique aircraft panel can cover many centimetre-scale rock
// triangles in plan view. Reuse its first normal on every candidate.
struct Panel {
    double nx, ny, nz;
    Axis plane;

    void assign(Triangle a, Triangle b, double pad) {
        auto n = cross(a.b - a.a, a.c - a.a);
        nx = n.x;
        ny = n.y;
        nz = n.z;
        auto at = project(a), to = project(b);
        double e = pad * (std::abs(nx) + std::abs(ny) + std::abs(nz));
        plane = {at.lo - e, at.hi + e, to.lo - at.lo, to.hi - at.hi};
    }

    Range project(Triangle t) const {
        V3 n{nx, ny, nz};
        return range(dot(n, t.a), dot(n, t.b), dot(n, t.c));
    }

    // A tile contains up to 64 rock triangles. Clip its box to the
    // moving panel's first normal before visiting any of them.
    bool clip(Interval &time, V3 centre, V3 extent) const {
        double d = dot({nx, ny, nz}, centre);
        double r = std::abs(nx) * extent.x + std::abs(ny) * extent.y + std::abs(nz) * extent.z;
        return plane.clip(time, d - r, d + r);
    }

    bool clip(Interval &time, Triangle t) const {
        auto r = project(t);
        return plane.clip(time, r.lo, r.hi);
    }
};

struct Track {
    Motion motion;
    Segment segment;
    Bounds box;
    FaceBox occupied;
    bool ready = false;

    Track(const Body &b, const Piece &p, const Segment &s)
        : motion(b, p), segment(motion.segment(s)), box(motion.sweep(segment)) {}
};

// Reserve bounded scratch on first use in a physics thread. Leave
// untouched paths uninitialised, keeping large face arrays off the stack.
struct Workspace {
    static constexpr int faces = std::tuple_size_v<decltype(Hull::faces)>;
    Path paths[std::tuple_size_v<decltype(Hull::vertices)>];
    FaceBox boxes[faces];
    Panel panels[faces];
    struct Pair {
        uint16_t track, face;
    };
    Pair candidates[faces];

    static Workspace &get() {
        thread_local auto storage = std::make_unique_for_overwrite<Workspace>();
        return *storage;
    }
};

struct Sweep {
    const Hull &h;
    Bounds query;
    Witness &hit;
    double start, duration;
    std::optional<Track> tracks[std::tuple_size_v<decltype(h.pieces)>];
    Workspace &work = Workspace::get();
    int count{}, selected{};

    Sweep(const Hull &hull, Bounds q, const Body &body, const Segment &s, Witness &w)
        : h(hull), query(q), hit(w), start(s.start), duration(s.duration()) {
        for (int i = 0; i < h.pieceCount; ++i) {
            auto &t = tracks[count++].emplace(body, h.pieces[i], s);
            if (t.box.low.z <= 0.) {
                plane::sweep(t.motion, t.segment, h.vertices.data() + h.pieces[i].vertexStart, 0.,
                             hit);
            }
        }
    }

    double limit() const { return std::min(1., (hit.time - start) / duration); }

    void prepare(Track &t) {
        auto &m = t.motion;
        auto &p = m.piece;
        auto &s = t.segment;
        auto points = work.paths + p.vertexStart;
        Bounds first, last;
        for (int i = 0; i < p.count; ++i) {
            auto v = h.vertices[p.vertexStart + i].position();
            auto a = s.a(m.local(v, s.start)), b = s.b(m.local(v, s.end));
            points[i] = {a.x, a.y, a.z, b.x, b.y, b.z};
            if (i == 0) {
                first = {a, a};
                last = {b, b};
            }
            include(first, a);
            include(last, b);
        }
        auto pad = m.pad(s.duration());
        t.occupied = FaceBox::from(first, last, pad);
        for (int i = p.faceStart; i < p.faceStart + p.faces; ++i) {
            auto f = h.faces[i];
            Triangle a{points[f.a].from(), points[f.b].from(), points[f.c].from()};
            Triangle b{points[f.a].to(), points[f.b].to(), points[f.c].to()};
            work.boxes[i] = FaceBox::from(bounds(a), bounds(b), pad);
            work.panels[i].assign(a, b, pad);
        }
        t.ready = true;
    }

    bool intersects(Track &t, Bounds b) {
        if (!overlaps(t.box, b)) {
            return false;
        }
        if (!t.ready) {
            prepare(t);
        }
        return t.occupied.meets(b, limit());
    }

    bool accept(Bounds b) {
        if (hit.time <= start || !overlaps(b, query)) {
            return false;
        }
        for (int k = 0; k < count; ++k) {
            if (intersects(*tracks[k], b)) {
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
        auto centre = (b.low + b.high) * .5;
        auto extent = (b.high - b.low) * .5;
        auto end = limit();
        for (int k = 0; k < count; ++k) {
            auto &t = *tracks[k];
            if (!intersects(t, b)) {
                continue;
            }
            auto &p = t.motion.piece;
            for (int j = p.faceStart; j < p.faceStart + p.faces; ++j) {
                Interval time{0., end};
                if (work.boxes[j].clip(time, b) && work.panels[j].clip(time, centre, extent)) {
                    work.candidates[selected++] = {uint16_t(k), uint16_t(j)};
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
        double finish = limit();
        for (int i = 0; i < selected && finish > 0.; ++i) {
            auto [k, j] = work.candidates[i];
            Interval time{0., finish};
            if (!work.boxes[j].clip(time, b) || !work.panels[j].clip(time, t)) {
                continue;
            }
            auto &track = *tracks[k];
            auto &s = track.segment;
            auto p = track.motion.piece.vertexStart;
            auto f = h.faces[j];
            auto x = work.paths + p;
            Triangle a{x[f.a].from(), x[f.b].from(), x[f.c].from()};
            Triangle end{x[f.a].to(), x[f.b].to(), x[f.c].to()};
            a = a + (-t.a);
            end = end + (-t.a);
            auto n = rock.normal;
            double error = track.motion.pad(duration) *
                           (std::abs(n.x) + std::abs(n.y) + std::abs(n.z));
            auto lo = range(dot(n, a.a), dot(n, a.b), dot(n, a.c));
            auto hi = range(dot(n, end.a), dot(n, end.b), dot(n, end.c));
            if (!time.clip(lo.lo - error, hi.lo - lo.lo) ||
                !time.clip(-lo.hi - error, lo.hi - hi.hi)) {
                continue;
            }
            Triangle fixed{h.vertices[p + f.a].position(), h.vertices[p + f.b].position(),
                           h.vertices[p + f.c].position()};
            SweepFace{track.motion, fixed, rock}.visit(start, s.end, a, end, hit);
            finish = limit();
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
    auto c = column(field, surface, s.a.origin, true);
    if (c.normal.z > 0.) {
        hit = {s.start, {c.p.x, c.p.y, c.next}, c.normal};
        return;
    }
    Sweep visitor(hull, box, body, s, hit);
    visit(field, surface, box, visitor, body.travel);
}
} // namespace fly::contact::cliff
