// Offline clearance audit. Read the actual production subassemblies in this
// translation unit so that no tags, code or data enter the game binary.
#ifndef PANEL_SOURCE
#define PANEL_SOURCE "cockpit.cpp"
#endif
#include PANEL_SOURCE
#include "cooling.hpp"
#include "framing.hpp"

#include "triangles.hpp"
#include <cstdio>

namespace fly::wyvern {
void cooling(Builder &) {
} // nose only
} // namespace fly::wyvern

namespace {
// CPU evaluation of the same rest-pole joint and minimal bone rotations
// as shaders/{aviator,cockpit}_motion.glsl, for the four moving limbs.
struct Motion {
    double stick, roll, throttle, rudder;

    static V3 rotate(V3 a, V3 b, V3 p) {
        V3 k = cross(a, b) / norm2(a);
        V3 h = cross(k, p);
        return p + h + cross(k, h) / (1. + dot(a, b) / norm2(a));
    }

    V3 grip(int part, V3 p) const {
        if (part == 9) {
            return p + north * (std::copysign(.053, p.x) * rudder);
        }
        V3 origin = part == 7 ? V3{0, .145, .497} : V3{-.292, .056, .862};
        V3 shift = part == 7 ? V3{.072 * roll, -.068 * stick, 0} : V3{0, .077 * throttle, 0};
        double lever = part == 7 ? .600 : .140;
        shift.z = std::sqrt(lever * lever - norm2(shift));
        return origin + rotate(zenith * lever, shift, p - origin);
    }

    V3 point(int part, double weight, V3 p) const {
        if (part >= 3 && part <= 5) {
            return grip(part + 4, p);
        }
        if (part < 7 || part > 9) {
            return p;
        }
        if (weight >= 2.) {
            return grip(part, p);
        }
        double s = p.x < 0 ? -1. : 1.;
        V3 root, mid, end;
        if (part == 7) {
            root = {.183, -.241, 1.311};
            mid = {.21410345, -.13649142, .99953973};
            end = {.041, .076, 1.088};
        } else if (part == 8) {
            root = {-.183, -.241, 1.311};
            mid = {-.23934, -.29340, .99009};
            end = {-.287, -.010, 1.009};
        } else {
            root = {s * .091, -.222, .826};
            mid = {s * .14717317, .23284751, .86590381};
            end = {s * .130, .430, .424};
        }
        V3 goal = grip(part, end), a = mid - root, b = end - mid, t = goal - root;
        V3 centre = t * (.5 + .5 * (norm2(a) - norm2(b)) / norm2(t));
        V3 axis = a - t * (dot(a, t) / norm2(t));
        V3 knee =
            root + centre + axis * std::sqrt(std::max(0., norm2(a) - norm2(centre)) / norm2(axis));
        V3 fore = knee + rotate(b, goal - knee, p - mid);
        V3 outer = weight > 1. ? grip(part, p) : root + rotate(a, knee - root, p - root);
        return fore + (outer - fore) * std::abs(weight - 1.);
    }

    Model move(const Model &original) const {
        Model m = original;
        for (auto &v : m.vertices) {
            int part = int(v.param.z);
            double w = 4. * (v.param.z - part);
            v.point = pack(point(part, w, v.point.xyz()), v.point.w);
        }
        return m;
    }
};

void validate() {
    Triangle plate({0., 0., 0.}, {1., 0., 0.}, {0., 1., 0.});
    Triangle face({.2, .2, .1}, {.2, .4, .1}, {.4, .2, .1});
    Triangle edge({.6, .6, .0}, {.9, .8, .0}, {.8, .9, .0});
    Triangle cross({.1, .1, -.1}, {.1, .1, .1}, {.1, .2, .1});
    assert(std::abs(clearance2(plate, face) - .01) < 1.e-12);
    assert(std::abs(clearance2(plate, edge) - .02) < 1.e-12);
    assert(clearance2(plate, cross) == 0.);
}

void print(const char *id, const Query &q) {
    std::printf("%s,%.3f,%d,%d,%d,%d\n", id, std::sqrt(q.gap2) * 1000, q.pairs, q.fixture, q.faces,
                q.other);
}
} // namespace

int main() {
    validate();
    Builder first, second, all;
    blindPanel(first);
    for (int s : {-1, 1}) {
        sidePanel(second, s);
        lowerPanel(second, s);
    }
    blindPanel(all);
    for (int s : {-1, 1}) {
        sidePanel(all, s);
        lowerPanel(all, s);
    }
    Tree tree(all);
    std::puts("region,gap_mm,touching_pairs,on_fixtures,on_dial,nearest_finish");
    auto check = [&](const char *name, auto create) {
        Builder b;
        create(b);
        print(name, tree.compare(b));
    };
    check("shell", [](Builder &b) { b.fuselage(); });
    check("glazing", [](Builder &b) { b.glazing(); });
    check("framing", [](Builder &b) { framing(b); });
    check("lining", [](Builder &b) { cockpitframe(b); });
    check("coaming", [](Builder &b) { coaming(b); });
    print("centre_overlap", Tree(second).compare(first));
    for (int side : {-1, 1}) {
        Builder upper, lower;
        sidePanel(upper, side);
        lowerPanel(lower, side);
        // The backing plates meet at their seam. Test protruding fixtures
        // separately so their clearance is measurable alongside that join.
        Model fixtures;
        fixtures.vertices = lower.vertices;
        for (size_t t = 0; t < lower.indices.size(); t += 3) {
            int finish = int(lower.vertices[lower.indices[t]].point.w);
            if (finish != panel && finish != texturePlate) {
                auto start = lower.indices.begin() + t;
                fixtures.indices.insert(fixtures.indices.end(), start, start + 3);
            }
        }
        assert(!fixtures.indices.empty());
        print(side < 0 ? "port_ledge" : "starboard_ledge", Tree(upper).compare(fixtures));
    }
    Builder crew, links;
    crew.crew();
    controls(links);
    auto moving = [&](const char *name, const Model &m, int part) {
        Model subset;
        std::vector<int> remap(m.vertices.size(), -1);
        for (size_t i = 0; i < m.indices.size(); i += 3) {
            if (int(m.vertices[m.indices[i]].param.z) == part) {
                for (int j = 0; j < 3; j++) {
                    auto old = m.indices[i + j];
                    if (remap[old] < 0) {
                        remap[old] = int(subset.vertices.size());
                        subset.vertices.push_back(m.vertices[old]);
                    }
                    subset.indices.push_back(remap[old]);
                }
            }
        }
        assert(!subset.indices.empty());
        auto neutral = Motion{}.move(subset);
        for (size_t i = 0; i < subset.vertices.size(); ++i) {
            assert(norm2(neutral.vertices[i].point.xyz() - subset.vertices[i].point.xyz()) < 1e-14);
        }
        Query minimum;
        for (int i = -2; i <= 2; ++i) {
            for (int j = -2; j <= (part == 7 || part == 3 ? 2 : -2); ++j) {
                Motion motion{i * .5, j * .5, i * .5, i * .5};
                auto q = tree.compare(motion.move(subset));
                if (q.gap2 < minimum.gap2) {
                    minimum = q;
                }
            }
        }
        print(name, minimum);
    };
    moving("stick_arm", crew, 7);
    moving("throttle_arm", crew, 8);
    moving("legs", crew, 9);
    moving("stick", links, 3);
    moving("throttle", links, 4);
}
