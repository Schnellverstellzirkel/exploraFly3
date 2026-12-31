#include "rotation.hpp"
#include "traveler.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>

using namespace fly;

namespace {
// Exclude any 8x8 tile that touches the cabin. Test the triangle's
// outward half planes with the support of a complete tile. This also
// catches thin wires with no sample centre on the surface.
constexpr int width = 240, height = 135;

struct TilePoint {
    double x, y;
};

struct Edge {
    double a, b, c;

    Edge(TilePoint p, TilePoint q, TilePoint r) {
        a = q.y - p.y;
        b = p.x - q.x;
        if (a * (r.x - p.x) + b * (r.y - p.y) < 0.) {
            a = -a;
            b = -b;
        }
        c = -a * p.x - b * p.y + std::max(0., a) + std::max(0., b);
    }

    bool outside(int x, int y) const { return a * x + b * y + c < 0.; }
};

using Mask = std::array<uint8_t, width * height>;

void cover(Mask &mask, TilePoint p, TilePoint q, TilePoint r) {
    int x0 = std::max(0, int(std::floor(std::min({p.x, q.x, r.x}))));
    int y0 = std::max(0, int(std::floor(std::min({p.y, q.y, r.y}))));
    int x1 = std::min(width, int(std::floor(std::max({p.x, q.x, r.x}))) + 1);
    int y1 = std::min(height, int(std::floor(std::max({p.y, q.y, r.y}))) + 1);
    if (x1 <= x0 || y1 <= y0) {
        return;
    }
    Edge a(p, q, r), b(q, r, p), c(r, p, q);
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            if (!a.outside(x, y) && !b.outside(x, y) && !c.outside(x, y)) {
                mask[y * width + x] = 1;
            }
        }
    }
}
} // namespace

int main(int argc, char **argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: survey-exterior path.track cabin.mask\n");
        return 2;
    }
    auto model = traveler::interior();
    std::vector<V3> eye(model.vertices.size());
    std::ifstream path(argv[1], std::ios::binary);
    std::ofstream out(argv[2], std::ios::binary);
    for (int frame = 0; frame < 930; ++frame) {
        std::array<float, 16> key;
        if (!path.read(reinterpret_cast<char *>(key.data()), sizeof(key))) {
            throw std::runtime_error("Incomplete cabin trajectory");
        }
        auto basis = spin({key[6], key[8], -key[7]});
        V3 offset{key[9], key[11], -key[10]};
        for (size_t i = 0; i < eye.size(); ++i) {
            eye[i] = basis * model.vertices[i].point.xyz() + offset;
            if (!(norm2(eye[i]) < 400.)) {
                throw std::runtime_error("Invalid cabin pose");
            }
        }
        Mask mask{};
        // The sill, seat and wings cross the eye plane. Clip each
        // triangle before perspective division, using the game's near.
        constexpr double near = .025;
        for (size_t i = 0; i < model.indices.size(); i += 3) {
            TilePoint polygon[4];
            unsigned count = 0;
            auto add = [&](V3 v) {
                polygon[count++] = {(960. + 1575. * v.x / v.y) / 8.,
                                    (540. - 1575. * v.z / v.y) / 8.};
            };
            V3 a = eye[model.indices[i + 2]];
            for (size_t j = 0; j < 3; j++) {
                V3 b = eye[model.indices[i + j]];
                if ((a.y >= near) != (b.y >= near)) {
                    add(a + (b - a) * ((near - a.y) / (b.y - a.y)));
                }
                if (b.y >= near) {
                    add(b);
                }
                a = b;
            }
            for (unsigned j = 2; j < count; ++j) {
                cover(mask, polygon[0], polygon[j - 1], polygon[j]);
            }
        }
        out.write(reinterpret_cast<const char *>(mask.data()), mask.size());
    }
    out.close();
    if (!out || path.peek() != EOF) {
        throw std::runtime_error("Mask or trajectory size mismatch");
    }
}
