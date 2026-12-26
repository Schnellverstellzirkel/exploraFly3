#include "hinges.hpp"
#include "rotation.hpp"
#include <cstdio>
#include <map>

using namespace fly;
using namespace fly::wyvern;

namespace {
using Coord = std::array<int, 3>;

struct Edge {
    int count{}, orientation{};
};

struct Surface {
    unsigned triangles{};
    double area{}, sweep{};
    std::map<std::pair<Coord, Coord>, Edge> edges;
};

Coord key(V3 p) {
    auto metre = [](double x) { return int(std::round(x * 1e5)); };
    return {metre(p.x), metre(p.y), metre(p.z)};
}

struct Motion {
    V3 pivot, axis;
    double degrees;
};

Motion motion(int id) {
    double side = (id == 10 || id == 12 || id == 15 || id == 17) ? -1. : 1.;
    if (id == 14) {
        return {{0., rudder.y, rudder.start}, unit({0., rudder.sweep, 1.}), 28.};
    }
    auto h = (id <= 11 ? aileron : id <= 13 ? elevator : id <= 16 ? brakeUpper : brakeLower);
    double angle = id == 10 ? 16. : id == 11 ? -23. : id <= 13 ? -24. : id <= 16 ? -97. : 63.;
    return {{h.start * side, h.y, h.z}, unit({1., side * h.sweep, side * h.rise}), angle};
}
} // namespace

int main() {
    Builder b;
    b.wings();
    b.empennage();
    std::array<Surface, 19> surfaces;
    double rigidity = 0.;
    for (size_t i = 0; i < b.indices.size(); i += 3) {
        auto vertex = [&](int k) { return b.vertices.at(b.indices.at(i + k)); };
        auto v = vertex(0);
        int part = int(v.param.z);
        if (vertex(1).param.z != part || vertex(2).param.z != part) {
            return 1;
        }
        if (!part) {
            continue;
        }
        if (part < 10 || part > 18) {
            return 2;
        }
        auto &s = surfaces[part];
        V3 a = v.point.xyz(), d = vertex(1).point.xyz(), c = vertex(2).point.xyz();
        V3 normal = cross(d - a, c - a);
        if (norm2(normal) < 1e-18) {
            continue;
        }
        auto m = motion(part);
        auto rotation = spin(m.axis * rad(m.degrees));
        auto move = [&](V3 p) { return rotation * (p - m.pivot) + m.pivot; };
        s.area += .5 * fly::length(normal);
        s.triangles++;
        for (int j = 0; j < 3; j++) {
            V3 p = vertex(j).point.xyz(), q = vertex((j + 1) % 3).point.xyz();
            auto x = key(p), y = key(q);
            auto &edge = s.edges[std::minmax(x, y)];
            ++edge.count;
            edge.orientation += x < y ? 1 : -1;
            rigidity =
                std::max(rigidity, std::abs(fly::length(move(p) - move(q)) - fly::length(p - q)));
            double dist = part == 14 ? move(p).x - p.x : move(p).z - p.z;
            if (std::abs(dist) > std::abs(s.sweep)) {
                s.sweep = dist;
            }
        }
    }
    int open = 0;
    for (int id = 10; id <= 18; ++id) {
        auto &s = surfaces[id];
        int bad = 0;
        for (auto &[key, edge] : s.edges) {
            if (edge.count != 2 || edge.orientation != 0) {
                ++bad;
                if (bad == 1) {
                    printf("first open edge %d %d %d -> %d %d %d · c=%d o=%d\n", key.first[0],
                           key.first[1], key.first[2], key.second[0], key.second[1], key.second[2],
                           edge.count, edge.orientation);
                }
            }
        }
        printf("Hinge %d · %u triangles · %.4f m² · full deflection %+.3f m · %d bad edges\n", id,
               s.triangles, s.area, s.sweep, bad);
        if (s.triangles < 40 || s.area < .5 || std::abs(s.sweep) < .1) {
            return 3;
        }
        if ((s.sweep < 0) != (id == 10 || id > 16)) {
            return 4;
        }
        open += bad;
    }
    printf("Rigid edge length residual %.3g m\n", rigidity);
    return open || rigidity > 1e-12 ? 5 : 0;
}
