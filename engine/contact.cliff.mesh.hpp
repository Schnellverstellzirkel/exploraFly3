#pragma once
#include "contact.cliff.hpp"
#include "contact.wedge.hpp"
#include <bit>
#include <memory>

namespace fly::contact::cliff {
struct Range {
    double lo, hi;
    Range operator+(Range r) const { return {lo + r.lo, hi + r.hi}; }
    Range operator*(double k) const {
        return k >= 0. ? Range{lo * k, hi * k} : Range{hi * k, lo * k};
    }
    Range weighted(Range w) const {
        return {lo * (lo < 0. ? w.hi : w.lo), hi * (hi > 0. ? w.hi : w.lo)};
    }
};

inline Range range(double a, double b, double c) {
    return {std::min({a, b, c}), std::max({a, b, c})};
}

inline bool overlaps(const Bounds &a, const Bounds &b) {
    return a.low.x <= b.high.x && a.low.y <= b.high.y && a.low.z <= b.high.z &&
           b.low.x <= a.high.x && b.low.y <= a.high.y && b.low.z <= a.high.z;
}

inline void include(Bounds &b, V3 p) {
    b.low = {std::min(b.low.x, p.x), std::min(b.low.y, p.y), std::min(b.low.z, p.z)};
    b.high = {std::max(b.high.x, p.x), std::max(b.high.y, p.y), std::max(b.high.z, p.z)};
}

inline Bounds bounds(const Triangle &t) {
    Bounds b{t.a, t.a};
    include(b, t.b);
    include(b, t.c);
    return b;
}

// Every bilinear sample lies between its four source codes. At each
// octave use the tightest power-of-two blocks covering the whole texel
// interval, including periodic wraps, in at most four lookups.
struct Limits {
    struct Extrema {
        int16_t lo, hi;
        Extrema combine(Extrema v) const { return {std::min(lo, v.lo), std::max(hi, v.hi)}; }
    };
    static constexpr int n = joint::side;
    static constexpr int count = (4 * n * n - 1) / 3;
    std::array<Extrema, count> pyramid[2];

    explicit Limits(const joint::Charts &f) {
        for (int k = 0; k < 2; ++k) {
            auto a = pyramid[k].data();
            for (int i = 0; i < n * n; ++i) {
                auto q = f.values[i];
                auto z = k == 0 ? q.east : q.north;
                a[i] = {z, z};
            }
            for (int s = n; s > 1; s /= 2) {
                auto out = a + s * s;
                for (int y = 0; y < s; y += 2) {
                    for (int x = 0; x < s; x += 2) {
                        auto b = a + s * y + x;
                        *out++ = b[0].combine(b[1]).combine(b[s]).combine(b[s + 1]);
                    }
                }
                a += s * s;
            }
        }
    }

    Range sample(int k, Range u, Range v) const {
        int x = int(std::floor(u.lo)), y = int(std::floor(v.lo));
        int a = int(std::floor(u.hi)) + 1, b = int(std::floor(v.hi)) + 1;
        // Near a contact the two lowest octaves often span only one
        // or two texel intervals. Include their exact cut positions
        // and any intervening integer break in each direction.
        if (a - x <= 2 && b - y <= 2) {
            auto line = [](double l, double m, double h, double from, double to, bool two) {
                double left = l + from * (m - l);
                double right = two ? m + (to - 1.) * (h - m) : l + to * (m - l);
                return range(left, two ? m : left, right);
            };
            auto at = [&](int j) {
                auto p = pyramid[k].data() + (j & (n - 1)) * n;
                return line(p[x & (n - 1)].lo, p[(x + 1) & (n - 1)].lo, p[a & (n - 1)].lo,
                            u.lo - x, u.hi - x, a - x == 2);
            };
            auto l = at(y), m = at(y + 1), h = b - y == 2 ? at(b) : m;
            auto low = line(l.lo, m.lo, h.lo, v.lo - y, v.hi - y, b - y == 2);
            auto high = line(l.hi, m.hi, h.hi, v.lo - y, v.hi - y, b - y == 2);
            return Range{low.lo, high.hi} * (4. / 32767.);
        }
        if (a - x <= 3 && b - y <= 3) {
            auto line = [&](int j) {
                auto p = pyramid[k].data() + (j & (n - 1)) * n;
                auto l = p[x & (n - 1)].combine(p[(x + 1) & (n - 1)]);
                auto r = p[(a - 1) & (n - 1)].combine(p[a & (n - 1)]);
                return l.combine(r);
            };
            auto r = line(y).combine(line(y + 1)).combine(line(b - 1)).combine(line(b));
            return {r.lo * (4. / 32767.), r.hi * (4. / 32767.)};
        }
        int level = std::min(8, int(std::bit_width(unsigned(std::max(a - x, b - y)))));
        int width = n >> level;
        auto p = pyramid[k].data() + 4 * (n * n - width * width) / 3;
        auto row = [&](int j) {
            auto r = p + ((j & (n - 1)) >> level) * width;
            return r[(x & (n - 1)) >> level].combine(r[(a & (n - 1)) >> level]);
        };
        auto interval = row(y).combine(row(b));
        return {interval.lo * (4. / 32767.), interval.hi * (4. / 32767.)};
    }

    Range slip(Range s, Range z, int k, V3 gain) const {
        auto u = s + z * (k ? .140540835 : .052407779);
        auto v = z * (k ? .898794046 : .787) + s * (k ? -.433854129 : -.616);
        return sample(k, u, v) * gain.x + sample(k, u * 5.17, v * 5.17) * gain.y +
               sample(k, u * 26.87, v * 26.87) * gain.z;
    }
};

struct Node {
    V3 p;
    double w;
};

struct Strip {
    Node a, b, c;

    // Canonical near-field tessellation, independent of user zoom.
    // Degenerate boundary triangles stitch to an entirely pinned edge.
    static constexpr int n = 32;
    Node at(int i, int j) const {
        if (j == 0 && a.w == 0. && b.w == 0.) {
            return i < n / 2 ? a : b;
        }
        if (i == 0 && a.w == 0. && c.w == 0.) {
            return j < n / 2 ? a : c;
        }
        if (i + j == n && b.w == 0. && c.w == 0.) {
            return j < n / 2 ? b : c;
        }
        double x = n - i - j, y = i, z = j;
        return {(a.p * x + b.p * y + c.p * z) / n, (a.w * x + b.w * y + c.w * z) / n};
    }

    // The second shear depends on the interval produced by the first.
    // Use this only to reject unreachable faces. Surviving tests always
    // use actual vertices of the tessellated surface.
    Bounds bound(const Limits &limits, V3 offset, V3 gain) const {
        auto box = bounds({a.p, b.p, c.p});
        auto project = [&](V3 axis) {
            return range(dot(a.p - offset, axis), dot(b.p - offset, axis), dot(c.p - offset, axis));
        };
        auto z = Range{box.low.z, box.high.z}, w = range(a.w, b.w, c.w);
        auto dv = limits.slip(project(joint::U), z, 0, gain).weighted(w);
        auto du = limits.slip(project(joint::V) + dv, z, 1, gain).weighted(w);
        auto dx = du * joint::dualU.x + dv * joint::dualV.x;
        auto dy = du * joint::dualU.y + dv * joint::dualV.y;
        V3 pad{cushion, cushion, cushion};
        return {box.low + V3{dx.lo, dy.lo} - pad, box.high + V3{dx.hi, dy.hi} + pad};
    }
};

// Matching the order in strips.comp matters. A horizontal cut can meet
// either of the short edges, and an unmoved edge has only two vertices.
template <class Emit> inline void split(Node a, Node b, Node c, Emit emit) {
    bool flip = false;
    auto sort = [&](Node &p, Node &q) {
        if (p.p.z > q.p.z) {
            std::swap(p, q);
            flip = !flip;
        }
    };
    sort(a, b);
    sort(b, c);
    sort(a, b);
    auto part = [&](Node p, Node q, Node r) {
        if (norm2(q.p - p.p) != 0. && norm2(r.p - p.p) != 0. && norm2(q.p - r.p) != 0.) {
            emit(flip ? Strip{p, r, q} : Strip{p, q, r});
        }
    };
    auto cut = [](Node p, Node q, double z) {
        double f = (z - p.p.z) / (q.p.z - p.p.z);
        if (p.w == 0. && q.w == 0.) {
            return f < .5 ? p : q;
        }
        return Node{{p.p.x + (q.p.x - p.p.x) * f, p.p.y + (q.p.y - p.p.y) * f, z},
                    p.w + (q.w - p.w) * f};
    };
    double start = (std::floor(a.p.z / spacing) + 1.) * spacing;
    if (start >= c.p.z || c.p.z - start > 96 * spacing || !(a.w + b.w + c.w)) {
        part(a, b, c);
        return;
    }
    Node l = a, r = a;
    bool passed = false;
    for (double z = start;; z += spacing) {
        bool last = z >= c.p.z;
        auto p = last ? c : cut(a, c, z);
        auto q = last ? c : z < b.p.z ? cut(a, b, z) : cut(b, c, z);
        if (!passed && z >= b.p.z) {
            part(l, r, b);
            part(l, b, p);
            if (!last && z > b.p.z) {
                part(p, b, q);
            }
            passed = true;
        } else {
            part(l, r, q);
            if (!last) {
                part(l, q, p);
            }
        }
        if (last) {
            return;
        }
        l = p;
        r = q;
    }
}
} // namespace fly::contact::cliff
