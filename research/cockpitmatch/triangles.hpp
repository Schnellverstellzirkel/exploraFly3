#pragma once
#include "wyvern.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>
#include <vector>

namespace {
using namespace fly;
using namespace fly::wyvern;
constexpr double infinity = std::numeric_limits<double>::infinity();

struct Box {
    V3 lo{infinity, infinity, infinity}, hi{-infinity, -infinity, -infinity};

    void add(V3 p) {
        lo.x = std::min(lo.x, p.x);
        lo.y = std::min(lo.y, p.y);
        lo.z = std::min(lo.z, p.z);
        hi.x = std::max(hi.x, p.x);
        hi.y = std::max(hi.y, p.y);
        hi.z = std::max(hi.z, p.z);
    }

    bool intersects(V3 a, V3 d, double end) const {
        double begin = 0;
        auto slab = [&](double low, double high, double start, double dir) {
            if (dir == 0) {
                return low <= start && start <= high;
            }
            double near = (low - start) / dir, far = (high - start) / dir;
            if (near > far) {
                std::swap(near, far);
            }
            begin = std::max(begin, near);
            end = std::min(end, far);
            return begin <= end;
        };
        return slab(lo.x, hi.x, a.x, d.x) && slab(lo.y, hi.y, a.y, d.y) &&
               slab(lo.z, hi.z, a.z, d.z);
    }

    double bound(const Box &b) const {
        V3 p = lo - b.hi, q = b.lo - hi;
        return norm2(
            {std::max({0., p.x, q.x}), std::max({0., p.y, q.y}), std::max({0., p.z, q.z})});
    }
};

struct Triangle {
    V3 p[3];
    int finish;
    Box box;

    explicit Triangle(const Model &m, size_t i) {
        for (int j = 0; j < 3; j++) {
            auto &v = m.vertices[m.indices[i + j]];
            p[j] = v.point.xyz();
            box.add(p[j]);
        }
        finish = int(m.vertices[m.indices[i]].point.w);
    }

    Triangle(V3 a, V3 b, V3 c) : p{a, b, c}, finish(panel) {
        for (V3 x : p) {
            box.add(x);
        }
    }

    double hit(V3 a, V3 d) const {
        V3 x = p[1] - p[0], y = p[2] - p[0], h = cross(d, y);
        double det = dot(x, h);
        if (std::abs(det) < 1e-16) {
            return infinity;
        }
        V3 s = a - p[0];
        double u = dot(s, h) / det;
        if (u < 0 || u > 1) {
            return infinity;
        }
        V3 q = cross(s, x);
        double v = dot(d, q) / det;
        if (v < 0 || u + v > 1) {
            return infinity;
        }
        return dot(y, q) / det;
    }

    bool crosses(V3 a, V3 b) const {
        double t = hit(a, b - a);
        return t >= 0 && t <= 1;
    }

    double faceDistance2(V3 p0) const {
        // Distance to the plane only when the projected point is inside.
        V3 x = p[1] - p[0], y = p[2] - p[0], s = p0 - p[0], n = cross(x, y);
        double d = norm2(n);
        if (d < 1e-28) {
            return infinity;
        }
        double a = dot(cross(s, y), n), b = dot(cross(x, s), n);
        if (a < 0 || b < 0 || a + b > d) {
            return infinity;
        }
        double ar = dot(n, s);
        return ar * ar / d;
    }
};

double edgeDistance2(V3 a, V3 b, V3 c, V3 d) {
    // Constrained minimum on two closed segments. Handle zero-length
    // and parallel edges by testing each endpoint against the other edge.
    V3 x = b - a, y = d - c, s = a - c;
    double xx = norm2(x), yy = norm2(y), xy = dot(x, y), sx = dot(x, s), sy = dot(y, s);
    auto test = [](V3 p, V3 dir, double span, double side) {
        return norm2(p - dir * (span > 0 ? std::clamp(side / span, 0., 1.) : 0.));
    };
    double best = std::min({test(s, y, yy, sy), test(s + x, y, yy, sy + xy), test(-s, x, xx, -sx),
                            test(y - s, x, xx, xy - sx)});
    double det = xx * yy - xy * xy;
    if (det > xx * yy * 1e-14) {
        double u = (xy * sy - yy * sx) / det, v = (xx * sy - xy * sx) / det;
        if (u > 0 && u < 1 && v > 0 && v < 1) {
            best = std::min(best, norm2(s + x * u - y * v));
        }
    }
    return best;
}

double clearance2(const Triangle &a, const Triangle &b) {
    double best = infinity;
    for (int i = 0; i < 3; i++) {
        int j = (i + 1) % 3;
        if (a.crosses(b.p[i], b.p[j]) || b.crosses(a.p[i], a.p[j])) {
            return 0.;
        }
        best = std::min({best, a.faceDistance2(b.p[i]), b.faceDistance2(a.p[i])});
        for (int k = 0; k < 3; k++) {
            best = std::min(best, edgeDistance2(a.p[i], a.p[j], b.p[k], b.p[(k + 1) % 3]));
        }
    }
    return best;
}

struct Query {
    double gap2 = infinity;
    int pairs = 0, fixture = 0, faces = 0;
    int other = -1;

    void submit(const Triangle &a, const Triangle &b) {
        if (a.box.bound(b.box) > gap2) {
            return;
        }
        double d = clearance2(a, b);
        if (d < gap2) {
            gap2 = d;
            other = a.finish;
        }
        if (d < 1e-18) {
            ++pairs;
            fixture += a.finish != panel && a.finish != texturePlate;
            faces += a.finish == dial;
        }
    }
};

struct Tree {
    struct Node {
        Box box;
        int left = -1, right = -1, begin, end;
    };

    std::vector<Triangle> triangles;
    std::vector<Node> nodes;

    explicit Tree(const Model &m) {
        for (size_t i = 0; i < m.indices.size(); i += 3) {
            triangles.emplace_back(m, i);
        }
        assert(!triangles.empty());
        build(0, int(triangles.size()));
    }

    int build(int begin, int end) {
        int k = int(nodes.size());
        nodes.push_back(Node{});
        auto &node = nodes.back();
        node.begin = begin;
        node.end = end;
        for (int i = begin; i < end; i++) {
            node.box.add(triangles[i].box.lo);
            node.box.add(triangles[i].box.hi);
        }
        if (end - begin > 8) {
            V3 r = node.box.hi - node.box.lo;
            V3 axis = r.x > r.y ? (r.x > r.z ? east : zenith) : (r.y > r.z ? north : zenith);
            int mid = (begin + end) / 2;
            std::nth_element(triangles.begin() + begin, triangles.begin() + mid,
                             triangles.begin() + end, [&](const Triangle &a, const Triangle &b) {
                                 return dot(axis, a.box.hi + a.box.lo) <
                                        dot(axis, b.box.hi + b.box.lo);
                             });
            int l = build(begin, mid), rchild = build(mid, end);
            nodes[k].left = l;
            nodes[k].right = rchild;
        }
        return k;
    }

    void cast(V3 a, V3 d, double &end, int &finish, int index = 0) const {
        const auto &node = nodes[index];
        if (!node.box.intersects(a, d, end)) {
            return;
        }
        if (node.left < 0) {
            for (int i = node.begin; i < node.end; ++i) {
                double t = triangles[i].hit(a, d);
                if (t > 0 && t < end) {
                    end = t;
                    finish = triangles[i].finish;
                }
            }
        } else {
            cast(a, d, end, finish, node.left);
            cast(a, d, end, finish, node.right);
        }
    }

    int firstBlocker(V3 from, V3 target) const {
        // Count only intersections strictly in front of the target surface.
        double end = 1. - 1.e-5;
        int finish = -1;
        cast(from, target - from, end, finish);
        return finish;
    }

    void query(const Triangle &t, Query &q, int k = 0) const {
        auto &node = nodes[k];
        if (node.box.bound(t.box) > q.gap2) {
            return;
        }
        if (node.left < 0) {
            for (int i = node.begin; i < node.end; i++) {
                q.submit(triangles[i], t);
            }
        } else {
            int a = node.left, b = node.right;
            if (nodes[a].box.bound(t.box) > nodes[b].box.bound(t.box)) {
                std::swap(a, b);
            }
            query(t, q, a);
            query(t, q, b);
        }
    }

    Query compare(const Model &m) const {
        Query out{};
        for (size_t i = 0; i < m.indices.size(); i += 3) {
            query(Triangle(m, i), out);
        }
        return out;
    }
};

} // namespace
