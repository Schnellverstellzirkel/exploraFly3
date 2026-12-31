#include "shoreflora_mesh.hpp"

namespace fly::shore {
namespace {
struct Random {
    uint32_t state;

    double symmetric() {
        state = state * 747796405u + 2891336453u;
        uint32_t x = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
        x ^= x >> 22u;
        return double(x >> 8u) * (2. / 16777216.) - 1.;
    }
};

uint32_t pair16(double x, double y) {
    auto encode = [](double s) {
        return uint32_t(int(std::round(std::clamp(s, -1., 1.) * 32767.))) & 65535u;
    };
    return encode(x) | (encode(y) << 16);
}

uint32_t four8(double x, double y, double z, double w) {
    auto encode = [](double s) {
        return uint32_t(int(std::round(std::clamp(s, -1., 1.) * 127.))) & 255u;
    };
    return encode(x) | (encode(y) << 8) | (encode(z) << 16) | (encode(w) << 24);
}

void variant(ShapeVertex *vertices, F4 *faces, F4 *bounds, Random &rng, bool abraded,
             bool slab, bool shoulder) {
    // Each corner is the intersection of one plane from each approximately
    // opposing pair. Diagonal dominance bounds the inverse and keeps all
    // six planes active. A common shear gives non-orthogonal joint systems.
    V3 planes[3][2];
    for (int k = 0; k < 3; ++k) {
        double a = .27 * rng.symmetric(), b = .24 * rng.symmetric();
        for (int s = 0; s < 2; ++s) {
            double u = a + .14 * rng.symmetric(), v = b + .14 * rng.symmetric();
            planes[k][s] = k == 0 ? V3{1, u, v} : k == 1 ? V3{v, 1, u} : V3{u, v, 1};
        }
    }
    V3 corners[8];
    V3 lower{10, 10, 10}, upper{-10, -10, -10};
    V3 taper = unit({rng.symmetric(), rng.symmetric(), rng.symmetric()}) * (abraded ? .19 : .46);
    for (int i = 0; i < 8; ++i) {
        auto x = planes[0][i & 1], y = planes[1][(i >> 1) & 1], z = planes[2][i >> 2];
        double u = (i & 1) ? .5 : -.5, v = (i & 2) ? .5 : -.5, w = (i & 4) ? .5 : -.5;
        auto p = (cross(y, z) * u + cross(z, x) * v + cross(x, y) * w) / dot(x, cross(y, z));
        // A projective deformation preserves the planar fracture faces
        // while allowing a wide joint to taper toward one end.
        p = p / (1. + dot(p, taper));
        corners[i] = p;
        lower = {std::min(p.x, lower.x), std::min(p.y, lower.y), std::min(p.z, lower.z)};
        upper = {std::max(p.x, upper.x), std::max(p.y, upper.y), std::max(p.z, upper.z)};
    }
    double width = .707 + .203 * rng.symmetric();
    double depth = width * (.68 + .21 * rng.symmetric());
    if (slab) {
        // The large, bedded pieces retain a common joint dip. Preserve the
        // worn end faces but break across a much thinner foliation sheet.
        width = shoulder ? .72 + .17 * rng.symmetric() : .63 + .21 * rng.symmetric();
        depth = shoulder ? .49 + .11 * rng.symmetric() : .292 + .122 * rng.symmetric();
    }
    V3 scale = {1. / (upper.x - lower.x), width / (upper.y - lower.y), depth / (upper.z - lower.z)};
    V3 centre = (upper + lower) * (abraded ? .46 : .32);
    double roll = (abraded ? .31 : .46) * rng.symmetric();
    auto twist = orientation(0., (abraded ? .28 : .55) * rng.symmetric(), roll);
    if (slab) {
        roll = .055 * rng.symmetric();
        twist = orientation(0., .095 * rng.symmetric(), roll);
    }
    double lift = depth * (.09 + .057 * rng.symmetric());
    double weathering = abraded ? .44 + .025 * rng.symmetric() : .28 + .111 * rng.symmetric();
    if (slab) {
        weathering = .41 + .086 * rng.symmetric();
    }
    auto transform = [&](V3 p) { return twist.world(p) + zenith * lift; };
    auto plane = [](V3 a, V3 b, V3 c) {
        V3 n = unit(cross(b - a, c - a));
        if (dot(n, a) < 0) {
            n = -n;
        }
        return pack(n, dot(n, a));
    };
    for (auto &p : corners) {
        p = hadamard(p - centre, scale);
    }
    for (int i = 0; i < 6; ++i) {
        int k = i / 2, a = (i & 1) << k;
        faces[i] = plane(transform(corners[a]), transform(corners[a ^ (1 << ((k + 1) % 3))]),
                         transform(corners[a ^ (1 << ((k + 2) % 3))]));
    }
    lower = {1, 1, 1};
    upper = {-1, -1, -1};
    double cuts[8][3];
    for (auto &cut : cuts) {
        double bite = weathering + (abraded ? .037 : .204) * rng.symmetric();
        for (auto &distance : cut) {
            distance = std::clamp(bite + (abraded ? .049 : .216) * rng.symmetric(), .044, .73);
        }
    }
    for (int i = 0; i < 8; ++i) {
        V3 broken[3];
        for (int k = 0; k < 3; ++k) {
            int other = i ^ (1 << k);
            double shrink = std::min(1., .945 / (cuts[i][k] + cuts[other][k]));
            auto p = corners[i] + (corners[other] - corners[i]) * (cuts[i][k] * shrink);
            auto n = twist.world(unit({p.x, p.y / (width * width), p.z / (depth * depth)}));
            broken[k] = p = transform(p);
            lower = {std::min(p.x, lower.x), std::min(p.y, lower.y), std::min(p.z, lower.z)};
            upper = {std::max(p.x, upper.x), std::max(p.y, upper.y), std::max(p.z, upper.z)};
            vertices[3 * i + k] = {pair16(p.x, p.y), pair16(p.z, width),
                                   four8(n.x, n.y, n.z, abraded ? .87 : weathering + (slab ? .16 : 0.)),
                                   pair16(depth, lift)};
        }
        faces[6 + i] = plane(broken[0], broken[1], broken[2]);
    }
    bounds[0] = pack(lower, .425 * std::cbrt(width * depth));
    bounds[1] = pack(upper, lift);
}
} // namespace

Library fractures() {
    Library out{};
    Random rng{0x8c726d43u};
    for (int i = 0; i < shapes; ++i) {
        variant(out.vertices.data() + i * shapeVertices, out.planes.data() + i * shapePlanes,
                out.bounds.data() + i * 2, rng, i >= 48 && i < 64, i >= 64, i >= 96);
    }
    auto *next = out.indices.data();
    auto triangle = [&](int a, int b, int c) {
        *next++ = uint16_t(a);
        *next++ = uint16_t(b);
        *next++ = uint16_t(c);
    };
    for (int k = 0; k < 3; ++k) {
        int u = (k + 1) % 3, v = (k + 2) % 3;
        for (int s = 0; s < 2; ++s) {
            int a = s << k, b = a ^ (1 << u), c = b ^ (1 << v), d = c ^ (1 << u);
            std::array<int, 8> loop{3 * a + u, 3 * b + u, 3 * b + v, 3 * c + v,
                                    3 * c + u, 3 * d + u, 3 * d + v, 3 * a + v};
            if (s == 0) {
                std::reverse(loop.begin(), loop.end());
            }
            for (int j = 1; j < 7; ++j) {
                triangle(loop[0], loop[j], loop[j + 1]);
            }
        }
    }
    for (int i = 0; i < 8; ++i) {
        bool reverse = (i ^ (i >> 1) ^ (i >> 2)) & 1;
        triangle(3 * i, 3 * i + 1 + int(!reverse), 3 * i + 1 + int(reverse));
    }
    return out;
}
} // namespace fly::shore
