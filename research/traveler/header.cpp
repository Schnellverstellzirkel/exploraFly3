#include "traveler.hpp"
#include <array>
#include <bit>
#include <cstdio>
#include <map>
#include <stdexcept>

using namespace fly;
#include "../../shaders/traveler.inc"

using Key3 = std::array<unsigned, 3>;
using Edge = std::array<Key3, 2>;

static Key3 key(F4 p) {
    return {std::bit_cast<unsigned>(p.x), std::bit_cast<unsigned>(p.y),
            std::bit_cast<unsigned>(p.z)};
}

int main() try {
    struct Count {
        int liner = 0, flange = 0, trim = 0, pad = 0;
    };

    std::map<Edge, Count> counts;
    auto mesh = traveler::interior();
    size_t faces = 0;
    for (size_t i = 0; i < mesh.size(); i += 3) {
        int part = int(mesh[i].point.w);
        if (part != FrameLiner && part != Gasket && part != Headliner && part != Reveal) {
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
            c.liner += part == FrameLiner;
            c.flange += part == Gasket;
            c.trim += part == Reveal;
            c.pad += part == Headliner;
        }
    }
    int outside = 0, flange = 0, trim = 0, pad = 0;
    for (auto &[edge, c] : counts) {
        if (!c.liner) {
            continue;
        }
        if (c.liner > 2 || c.liner + c.flange + c.trim + c.pad > 2) {
            throw std::runtime_error("Non-manifold cabin header");
        }
        if (c.liner == 1) {
            outside++;
            flange += c.flange;
            trim += c.trim;
            pad += c.pad;
        }
    }
    std::printf("%zu faces, %d perimeter edges. Exact joins to flange %d, return %d, pad %d.\n",
                faces, outside, flange, trim, pad);
    if (outside != 306 || flange != 100 || trim != 60 || pad != 63) {
        throw std::runtime_error("Split in cabin trim");
    }
    return 0;
} catch (const std::exception &error) {

    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
