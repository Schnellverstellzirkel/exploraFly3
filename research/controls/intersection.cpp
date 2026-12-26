#include "cockpit.hpp"
#include "rotation.hpp"
#include <cstdio>
#include <stdexcept>
using namespace fly;
using namespace fly::wyvern;

namespace {
// Reference for the lower-limb math in aviator_motion.glsl, applied
// directly to vertices from Builder::crew. The signed knee pole keeps
// the two legs apart as the opposing pedals travel through their arcs.
V3 leg(const Vertex &v, double yaw) {
    V3 p = v.point.xyz();
    double side = std::copysign(1., p.x);
    V3 root{side * .091, -.222, .826}, joint{side * .14717317, .23284751, .86590381},
        end{side * .130, .430, .424};
    V3 d{0, side * .053 * yaw, 0};
    V3 upperBone = joint - root, lowerBone = end - joint;
    V3 span = end + d - root;
    V3 centre = span * (.5 + .5 * (norm2(upperBone) - norm2(lowerBone)) / norm2(span));
    V3 pole = upperBone - span * (dot(upperBone, span) / norm2(span));
    V3 mid = root + centre + unit(pole) * std::sqrt(std::max(0., norm2(upperBone) - norm2(centre)));
    auto bone = [&](V3 a, V3 b, V3 anchor, V3 moved) {
        V3 k = cross(a, b) / norm2(a);
        V3 dp = cross(k, p - anchor);
        return p + (moved - anchor) + dp + cross(k, dp) / (1 + dot(a, b) / norm2(a));
    };
    double w = (v.param.z - 9) * 4;
    V3 upper = w < 1 ? bone(joint - root, mid - root, root, root) : p + d;
    V3 lower = bone(end - joint, end + d - mid, joint, mid);
    return lower + (upper - lower) * std::abs(w - 1);
}

struct Box {
    V3 lo{9, 9, 9}, hi{-9, -9, -9};

    void add(V3 q) {
        lo = {std::min(q.x, lo.x), std::min(q.y, lo.y), std::min(q.z, lo.z)};
        hi = {std::max(q.x, hi.x), std::max(q.y, hi.y), std::max(q.z, hi.z)};
    }

    bool meets(const Box &b) const {
        return hi.x >= b.lo.x && hi.y >= b.lo.y && hi.z >= b.lo.z && lo.x <= b.hi.x &&
               lo.y <= b.hi.y && lo.z <= b.hi.z;
    }
};

struct Triangle {
    V3 a, b, c;
    Box box;

    Triangle(V3 u, V3 v, V3 w) : a(u), b(v), c(w) {
        box.add(u);
        box.add(v);
        box.add(w);
    }

    bool edge(V3 p, V3 r) const {
        auto d = r - p, u = b - a, v = c - a;
        auto h = cross(d, v);
        auto det = dot(u, h);
        if (std::abs(det) < 1.e-14) {
            return false;
        }
        auto s = p - a;
        double x = dot(s, h) / det;
        if (x < 0 || x > 1) {
            return false;
        }
        auto q = cross(s, u);
        double y = dot(d, q) / det;
        if (y < 0 || x + y > 1) {
            return false;
        }
        double t = dot(v, q) / det;
        return t >= 0 && t <= 1;
    }

    bool hit(const Triangle &o) const {
        return box.meets(o.box) && (edge(o.a, o.b) || edge(o.b, o.c) || edge(o.c, o.a) ||
                                    o.edge(a, b) || o.edge(b, c) || o.edge(c, a));
    }
};

struct Cells {
    std::vector<Triangle> triangles;
    std::array<std::vector<unsigned>, 21 * 21 * 21> ids;

    static int cell(double value, double offset) {
        return std::clamp(int(25 * (value + offset)), 0, 20);
    }

    template <class F> void visit(const Box &b, F fn) const {
        for (int x = cell(b.lo.x, .42); x <= cell(b.hi.x, .42); x++) {
            for (int y = cell(b.lo.y, .1); y <= cell(b.hi.y, .1); y++) {
                for (int z = cell(b.lo.z, -.26); z <= cell(b.hi.z, -.26); z++) {
                    if (fn((x * 21 + y) * 21 + z)) {
                        return;
                    }
                }
            }
        }
    }

    void add(Triangle t) {
        visit(t.box, [&](int i) {
            ids[i].push_back(triangles.size());
            return false;
        });
        triangles.push_back(t);
    }

    // Lateral separation on the same line of constant body Y,Z.
    // These samples complement the full triangle crossings below.
    double gap(V3 p) const {
        double best = 1;
        Box b;
        b.add({0, p.y, p.z});
        b.add({std::copysign(.13, p.x), p.y, p.z});
        visit(b, [&](int i) {
            for (unsigned id : ids[i]) {
                auto &t = triangles[id];
                if (!b.meets(t.box)) {
                    continue;
                }
                V3 u = t.b - t.a, v = t.c - t.a, w = p - t.a;
                double det = cross(u, v).x;
                if (std::abs(det) < 1e-12) {
                    continue;
                }
                double y = cross(w, v).x / det, z = cross(u, w).x / det;
                if (y < 0 || z < 0 || y + z > 1) {
                    continue;
                }
                double x = t.a.x + u.x * y + v.x * z;
                if (x * p.x > 0) {
                    best = std::min(best, std::abs(x) - std::abs(p.x));
                }
            }
            return false;
        });
        return best;
    }

    bool hits(Triangle t) const {
        bool hit = false;
        visit(t.box, [&](int i) {
            for (unsigned id : ids[i]) {
                if (t.hit(triangles[id])) {
                    return hit = true;
                }
            }
            return false;
        });
        return hit;
    }
};

template <class F> void faces(const Builder &b, F fn) {
    for (size_t j = 0; j < b.indices.size(); j += 3) {
        fn(b.vertices[b.indices[j]], b.vertices[b.indices[j + 1]], b.vertices[b.indices[j + 2]]);
    }
}
} // namespace

int main() {
    Builder c, panel, pilot;
    controls(c);
    pilot.crew();
    panel.cockpit();
    Builder seatData, frameData;
    seatInterior(seatData);
    cockpitframe(frameData);
    auto exclude = [&](const Builder &assembly) {
        auto first =
            std::search(panel.vertices.begin(), panel.vertices.end(), assembly.vertices.begin(),
                        assembly.vertices.end(),
                        [](auto &a, auto &b) { return norm2(a.point.xyz() - b.point.xyz()) == 0; });
        if (first == panel.vertices.end()) {
            throw std::runtime_error("assembly index mismatch");
        }
        unsigned off = first - panel.vertices.begin();
        panel.indices.erase(std::remove_if(panel.indices.begin(), panel.indices.end(),
                                           [&](unsigned idx) {
                                               return idx >= off &&
                                                      idx < off + assembly.vertices.size();
                                           }),
                            panel.indices.end());
    };
    exclude(c);
    exclude(seatData);
    exclude(frameData);
    int clips = 0, poses = 0, rigid = 0, throttle = 0, shoe = 0;
    double gap = 1, heel = 1;
    for (int k = -4; k <= 4; ++k) {
        Cells legs;
        Box bound;
        faces(pilot, [&](auto &a, auto &b, auto &v) {
            if (int(a.param.z) != 9) {
                return;
            }
            Triangle t(leg(a, .25 * k), leg(b, .25 * k), leg(v, .25 * k));
            legs.add(t);
            bound.add(t.box.hi);
            bound.add(t.box.lo);
        });
        heel = std::min(heel, bound.lo.z - .315);
        faces(panel, [&](auto &a, auto &b, auto &v) {
            Triangle t(a.point.xyz(), b.point.xyz(), v.point.xyz());
            if (t.box.meets(bound) && legs.hits(t)) {
                clips++;
            }
        });
        // The pedal parts are designed to rest against the soles.
        // Include only the fixed heel rails and the reach adjuster.
        faces(c, [&](auto &a, auto &b, auto &v) {
            Triangle t(a.point.xyz(), b.point.xyz(), v.point.xyz());
            if (a.param.z == 0 && t.box.hi.z < .52 && t.box.lo.y > .39 && legs.hits(t)) {
                shoe++;
            }
        });
        auto crosses = [&](const Builder &assembly, float tag, auto move) {
            bool hit = false;
            faces(assembly, [&](auto &a, auto &b, auto &v) {
                if (a.param.z != tag || b.param.z != tag || v.param.z != tag || hit) {
                    return;
                }
                Triangle t(move(a), move(b), move(v));
                if (t.box.meets(bound) && legs.hits(t)) {
                    hit = true;
                }
            });
            return hit;
        };
        for (int i = -4; i <= 4; ++i) {
            V3 lever{-.292, .056, .862};
            Rotation power = spin(east * (-std::asin(.077 * i * .25 / .14)));
            auto throttleMove = [&](const Vertex &v) {
                return lever + power * (v.point.xyz() - lever);
            };
            throttle += crosses(c, 4, throttleMove) || crosses(pilot, 8.5f, throttleMove);
            for (int j = -4; j <= 4; ++j) {
                V3 pivot{0, .145, .497}, axis{.068 * j * .25, .072 * i * .25, 0};
                auto rot = spin(unit(axis) * std::asin(fly::length(axis) / .6));
                auto move = [&](const Vertex &v) { return pivot + rot * (v.point.xyz() - pivot); };
                poses += crosses(c, 3, move);
                rigid += crosses(pilot, 7.5f, move);
                for (auto &vertex : c.vertices) {
                    if (vertex.param.z == 3) {
                        V3 p = move(vertex);
                        if (p.z <= bound.hi.z && std::abs(p.x) > .035) {
                            gap = std::min(gap, legs.gap(p));
                        }
                    }
                }
            }
        }
    }
    std::printf("Leg contacts · panel %d · rails %d · throttle + left glove %d/81 · stick %d/729 · "
                "right glove %d/729\n",
                clips, shoe, throttle, poses, rigid);
    std::printf("Minimum sampled lateral stick gap %.2f mm · heel height above rail %.2f mm\n",
                1000 * gap, 1000 * heel);
    return clips || shoe || throttle || poses || rigid || gap <= 0 || heel <= 0 ? 1 : 0;
}
