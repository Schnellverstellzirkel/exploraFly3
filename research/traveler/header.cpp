#include "traveler.hpp"
#include <array>
#include <bit>
#include <cstdio>
#include <map>
#include <set>
#include <stdexcept>

using namespace fly;
#include "../../shaders/traveler.inc"

using Key3 = std::array<unsigned, 3>;
using Edge = std::array<Key3, 2>;

static Key3 key(F4 p) {
    return {std::bit_cast<unsigned>(p.x), std::bit_cast<unsigned>(p.y),
            std::bit_cast<unsigned>(p.z)};
}

using Triangle = std::array<V3, 3>;

static bool contact(Triangle a, Triangle b) {
    auto apart = [&](V3 d) {
        auto interval = [&](Triangle t) {
            std::array<double, 3> result{dot(d, t[0]), dot(d, t[1]), dot(d, t[2])};
            return std::pair{std::min({result[0], result[1], result[2]}),
                             std::max({result[0], result[1], result[2]})};
        };
        auto x = interval(a), y = interval(b);
        return x.first > y.second || x.second < y.first;
    };
    if (apart(east) || apart(north) || apart(zenith)) {
        return false;
    }
    auto norm = [](Triangle t) { return cross(t[1] - t[0], t[2] - t[0]); };
    if (apart(norm(a)) || apart(norm(b))) {
        return false;
    }
    for (int i = 0; i < 3; i++) {
        auto u = a[(i + 1) % 3] - a[i];
        if (apart(cross(norm(a), u))) {
            return false;
        }
        for (int j = 0; j < 3; j++) {
            auto v = b[(j + 1) % 3] - b[j];
            if (apart(cross(u, v)) || apart(cross(norm(b), v))) {
                return false;
            }
        }
    }
    return true;
}

static void latch(const std::vector<traveler::Vertex> &mesh) {
    std::map<Edge, int> joined;
    std::vector<Triangle> handle, adjacent;
    for (size_t i = 0; i < mesh.size(); i += 3) {
        int part = int(mesh[i].point.w);
        Triangle t{mesh[i].point.xyz(), mesh[i + 1].point.xyz(), mesh[i + 2].point.xyz()};
        if (part == Catch || part == Lever) {
            handle.push_back(t);
        }
        if (part == Gasket || part == FrameLiner || part == Headliner) {
            adjacent.push_back(t);
        }
        if (part < TopCover || part > Indicator) {
            continue;
        }
        V3 n = cross(t[1] - t[0], t[2] - t[0]);
        for (int j = 0; j < 3; ++j) {
            if (dot(mesh[i + j].normal.xyz(), n) <= 0.) {
                throw std::runtime_error("Fold in latch");
            }
            auto x = key(mesh[i + j].point), y = key(mesh[i + (j + 1) % 3].point);
            ++joined[{std::min(x, y), std::max(x, y)}];
        }
    }
    for (auto &[edge, n] : joined) {
        if (n != 2) {
            throw std::runtime_error("Open edge on the stamped parts");
        }
    }
    int hits = 0;
    for (auto a : handle) {
        for (auto b : adjacent) {
            hits += contact(a, b);
        }
    }
    std::printf("%zu closed latch edges, %d handle and surround intersections.\n", joined.size(),
                hits);
    if (hits || joined.empty()) {
        throw std::runtime_error("Check latch clearance");
    }
}

static void tabs(const std::vector<traveler::Vertex> &mesh) {
    std::map<Edge, int> joined;
    std::map<float, std::vector<Triangle>> clips;
    std::vector<Triangle> rail;
    for (size_t i = 0; i < mesh.size(); i += 3) {
        if (mesh[i].point.w != Reveal) {
            continue;
        }
        Triangle t{mesh[i].point.xyz(), mesh[i + 1].point.xyz(), mesh[i + 2].point.xyz()};
        float width = mesh[i].coordinates.w;
        if (width >= 0.) {
            rail.push_back(t);
            continue;
        }
        clips[width].push_back(t);
        for (int j = 0; j < 3; ++j) {
            auto a = key(mesh[i + j].point), b = key(mesh[i + (j + 1) % 3].point);
            ++joined[{std::min(a, b), std::max(a, b)}];
        }
    }
    if (clips.size() != 2) {
        throw std::runtime_error("Missing retainer tab");
    }
    for (auto &[edge, n] : joined) {
        if (n != 2) {
            throw std::runtime_error("Open edge on the retainer tabs");
        }
    }
    for (auto &[width, plate] : clips) {
        int hits = 0;
        for (auto a : plate) {
            for (auto b : rail) {
                hits += contact(a, b);
            }
        }
        if (!hits) {
            throw std::runtime_error("Retainer tab has left the rail");
        }
    }
    std::printf("%zu closed edges on %zu seated retainer tabs.\n", joined.size(), clips.size());
}

// Each fitting is open only on the flat pressed into the liner. Check the
// direction of every emitted triangle and both ends of each contact edge.
static void fittings(const std::vector<traveler::Vertex> &mesh) {
    std::set<Edge> directed;
    std::map<Key3, V3> points;
    std::vector<Triangle> sheet;
    for (size_t i = 0; i < mesh.size(); i += 3) {
        Triangle t{mesh[i].point.xyz(), mesh[i + 1].point.xyz(), mesh[i + 2].point.xyz()};
        if (mesh[i].point.w == FrameLiner) {
            sheet.push_back(t);
        }
        if (mesh[i].point.w != Fastener || mesh[i].coordinates.z >= 0.) {
            continue;
        }
        auto normal = cross(t[1] - t[0], t[2] - t[0]);
        for (int j = 0; j < 3; ++j) {
            auto a = key(mesh[i + j].point), b = key(mesh[i + (j + 1) % 3].point);
            points[a] = t[j];
            if (dot(normal, mesh[i + j].normal.xyz()) <= 0. || !directed.insert({a, b}).second) {
                throw std::runtime_error("Fold or duplicate edge on bow fitting");
            }
        }
    }
    auto seated = [&](V3 p) {
        for (auto t : sheet) {
            auto n = unit(cross(t[1] - t[0], t[2] - t[0]));
            if (std::abs(dot(n, p - t[0])) > 1.e-7) {
                continue;
            }
            int sides = 0;
            for (int j = 0; j < 3; ++j) {
                auto edge = unit(t[(j + 1) % 3] - t[j]);
                sides += dot(cross(edge, p - t[j]), n) >= -1.e-7;
            }
            if (sides == 3) {
                return true;
            }
        }
        return false;
    };
    std::map<Key3, Key3> contact;
    for (auto &[a, b] : directed) {
        if (!directed.contains({b, a}) &&
            (!seated(points.at(a)) || !contact.emplace(a, b).second)) {
            throw std::runtime_error("Open edge above seat");
        }
    }
    std::multiset<int> rings;
    while (!contact.empty()) {
        auto start = contact.begin()->first, p = start;
        int sides = 0;
        do {
            auto it = contact.find(p);
            if (it == contact.end()) {
                throw std::runtime_error("Discontinuous seat");
            }
            p = it->second;
            contact.erase(it);
            ++sides;
        } while (p != start);
        rings.insert(sides);
    }
    if (rings != std::multiset<int>{18, 18, 18, 24}) {
        throw std::runtime_error("Missing or split contact on bow fitting");
    }
    std::printf("%zu faces on bow fittings, four complete contacts.\n", directed.size() / 3);
}

int main() try {
    struct Count {
        int liner = 0, flange = 0, trim = 0, pad = 0, winding = 0;
        int post = 0;
    };

    std::map<Edge, Count> counts;
    auto geometry = traveler::interior();
    std::vector<traveler::Vertex> mesh;
    mesh.reserve(geometry.indices.size());
    for (auto i : geometry.indices) {
        mesh.push_back(geometry.vertices.at(i));
    }
    std::printf("%zu vertices, %zu indices, %zu bytes total.\n", geometry.vertices.size(),
                mesh.size(),
                geometry.vertices.size() * sizeof(traveler::Vertex) +
                    geometry.indices.size() * sizeof(uint16_t));
    latch(mesh);
    tabs(mesh);
    fittings(mesh);
    size_t faces = 0;
    for (size_t i = 0; i < mesh.size(); i += 3) {
        int part = int(mesh[i].point.w);
        if (part != FrameLiner && part != Gasket && part != Headliner && part != Reveal &&
            part != CanopyPost) {
            continue;
        }
        auto p = mesh[i].point.xyz(), q = mesh[i + 1].point.xyz(), r = mesh[i + 2].point.xyz();
        auto n = cross(q - p, r - p);
        faces += part == FrameLiner;
        for (int j = 0; j < 3; j++) {
            auto &a = mesh[i + j], &b = mesh[i + (j + 1) % 3];
            if (part == FrameLiner && !(dot(n, p) > 0. && dot(n, a.normal.xyz()) < 0.)) {
                throw std::runtime_error("Folded liner after float conversion");
            }
            auto x = key(a.point), y = key(b.point);
            auto &c = counts[{std::min(x, y), std::max(x, y)}];
            if (part == FrameLiner) {
                ++c.liner;
                c.winding += x < y ? 1 : -1;
            }
            c.flange += part == Gasket;
            c.trim += part == Reveal;
            c.pad += part == Headliner;
            c.post += part == CanopyPost && a.point.x < 0.f;
        }
    }
    std::set<Key3> points;
    std::map<Key3, Key3> perimeter;
    int edges = 0, flange = 0, trim = 0, pad = 0;
    int gasketEdges = 0, windowEdges = 0, upperRail = 0;
    for (auto &[edge, c] : counts) {
        gasketEdges += c.flange == 1;
        windowEdges += c.trim == 1;
        upperRail += c.trim && c.post;
        if (!c.liner) {
            continue;
        }
        ++edges;
        points.insert(edge[0]);
        points.insert(edge[1]);
        if (std::abs(c.winding) > 1 || c.liner + c.flange + c.trim + c.pad > 2) {
            throw std::runtime_error("Non-manifold cabin header");
        }
        if (c.liner == 1) {
            auto first = c.winding < 0 ? 1 : 0;
            if (!perimeter.emplace(edge[first], edge[1 - first]).second) {
                throw std::runtime_error("Branched cabin header edge");
            }
            flange += c.flange;
            trim += c.trim;
            pad += c.pad;
        }
    }
    // The closed joints are prescribed. Hidden spans are subdivided by
    // length, so their count can change when a survey is refined. Require
    // a disk with one oriented boundary and no interior cracks.
    if (perimeter.empty() || int(points.size()) - edges + int(faces) != 1) {
        throw std::runtime_error("Invalid cabin header topology");
    }
    const auto outside = perimeter.size();
    Key3 start = perimeter.begin()->first, next = start;
    do {
        auto it = perimeter.find(next);
        if (it == perimeter.end()) {
            throw std::runtime_error("Broken cabin header edge");
        }
        next = it->second;
        perimeter.erase(it);
    } while (next != start);
    std::printf("%zu faces, %zu perimeter edges. Exact joins to flange %d, return %d, pad %d.\n",
                faces, outside, flange, trim, pad);
    std::printf("Gasket and retainer boundaries %d and %d edges, aft rail %d joins.\n",
                gasketEdges, windowEdges, upperRail);
    // Each strip is twelve segments wide. The bow crosses the whole
    // windshield, the window returns form two independent strips.
    constexpr int post = 14;
    if (gasketEdges != 2 * (100 + post + 50 + 12) || windowEdges != 2 * (60 + post + 40 + 24) ||
        upperRail != 12) {
        throw std::runtime_error("Open joint at end of bow");
    }
    // 63 across the lower seam and six around the port pad return.
    if (!perimeter.empty() || flange != 100 + post || trim != 60 + post || pad != 63 + 6) {
        throw std::runtime_error("Split in cabin trim");
    }
    return 0;
} catch (const std::exception &error) {

    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
