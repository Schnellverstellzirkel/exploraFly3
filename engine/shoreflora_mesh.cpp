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

using Corners = std::array<V3, shapeVertices>;

// The first index of each triangle is the first corner of its face.
// Store just the adjacent planes in that corner's flat attribute.
constexpr auto neighbours = [] {
    std::array<uint32_t, shapeVertices> words{};
    for (int k = 0; k < shapePlanes; ++k) {
        auto &f = fractureFaces[k];
        uint32_t word = uint32_t(f.count) << 24;
        for (int j = 0; j < f.count; ++j) {
            int a = f.corner[j], b = f.corner[(j + 1) % f.count];
            for (int i : fractureCuts[a]) {
                for (int l : fractureCuts[b]) {
                    if (i == l && i != k) {
                        word |= uint32_t(i) << (j * 4);
                    }
                }
            }
        }
        words[f.corner[0]] = word;
    }
    return words;
}();

// A truncated octahedron has three pairs of opposing fracture planes
// and eight inclined facets. Perturb each plane independently. Shrink the
// perturbation if a competing facet would clip an incident triple.
Corners fracture(Random &rng, double wear) {
    std::array<V3, shapePlanes> base, delta, cut;
    const V3 axis[]{east, north, zenith};
    double reach = 1.53 + .16 * rng.symmetric();
    for (int i = 0; i < shapePlanes; ++i) {
        int signs = i - 6;
        base[i] = i < 6 ? axis[i / 2] * ((i & 1) ? 1. : -1.)
                        : V3{(signs & 1) ? 1. : -1., (signs & 2) ? 1. : -1.,
                             (signs & 4) ? 1. : -1.} / reach;
        delta[i] = V3{rng.symmetric(), rng.symmetric(), rng.symmetric()} * (.165 - wear * .113);
    }
    Corners corners;
    for (double strength : {1., .72, .52, .37, .26, 0.}) {
        for (int i = 0; i < shapePlanes; ++i) {
            cut[i] = base[i] + delta[i] * strength;
        }
        bool valid = true;
        for (int i = 0; i < shapeVertices && valid; ++i) {
            auto [u, v, w] = fractureCuts[i];
            auto a = cut[u], b = cut[v], c = cut[w];
            V3 t = cross(a, b);
            auto p = (t + cross(b, c) + cross(c, a)) / dot(t, c);
            for (int k = 0; k < shapePlanes; ++k) {
                if (k != u && k != v && k != w && dot(p, cut[k]) > .935) {
                    valid = false;
                    break;
                }
            }
            corners[i] = p;
        }
        if (valid) {
            break;
        }
    }
    return corners;
}

struct Extent {
    V3 low{10, 10, 10}, high{-10, -10, -10};
    void add(V3 p) {
        low = {std::min(p.x, low.x), std::min(p.y, low.y), std::min(p.z, low.z)};
        high = {std::max(p.x, high.x), std::max(p.y, high.y), std::max(p.z, high.z)};
    }
};

void variant(ShapeVertex *vertices, F4 *faces, F4 *bounds, Random &rng, bool abraded,
             bool slab, bool shoulder) {
    double wear = abraded ? .86 + .05 * rng.symmetric() : .28 + .15 * rng.symmetric();
    if (slab) {
        wear = .51 + .12 * rng.symmetric();
    }
    auto points = fracture(rng, wear);
    // A projective shear preserves fracture planes even where the sheet
    // thins. The principal axes sit obliquely to the fracture families.
    double roll = (slab ? .16 : .40) * rng.symmetric();
    double dip = .44 * rng.symmetric();
    auto oblique = orientation(.59 * rng.symmetric(), dip, roll);
    auto taper = unit({rng.symmetric(), rng.symmetric(), rng.symmetric()}) * (.32 - .26 * wear);
    Extent extent;
    for (auto &p : points) {
        p = oblique.world(p) / (1. + dot(p, taper));
        extent.add(p);
    }

    // Mobile, rounded deposits retain a larger short axis. The other
    // fragments follow gneiss talus measurements in research/blocks.
    double width = .69 + .19 * rng.symmetric();
    double depth = width * ((abraded ? .63 : .51) + .235 * rng.symmetric());
    if (slab) {
        width = shoulder ? .72 + .17 * rng.symmetric() : .63 + .21 * rng.symmetric();
        depth = shoulder ? .42 + .10 * rng.symmetric() : .25 + .10 * rng.symmetric();
    }
    V3 span = extent.high - extent.low;
    roll = (slab ? .055 : .24) * rng.symmetric();
    auto twist = orientation(0., (slab ? .095 : .26) * rng.symmetric(), roll);
    for (auto &p : points) {
        p = twist.world(hadamard(p, {1. / span.x, width / span.y, depth / span.z}));
    }

    // Centre the mass of the closed polyhedron over the support patch.
    // The first moment of each tetrahedron uses its four-vertex centroid.
    V3 moment{};
    double volume = 0.;
    for (auto &f : fractureFaces) {
        auto a = points[f.corner[0]];
        for (int j = 2; j < f.count; ++j) {
            auto b = points[f.corner[j - 1]], c = points[f.corner[j]];
            double part = dot(a, cross(b, c)) / 6.;
            moment += (a + b + c) * (.25 * part);
            volume += part;
        }
    }
    auto centre = moment / volume;
    double radius = 0.;
    for (auto &p : points) {
        p -= centre;
        radius = std::max(radius, length(p));
    }
    // Keep the centre inside the support section even at the steepest
    // allowed deposit slope. Preserve the collision query's outer radius.
    double lift = depth * (.105 + .045 * rng.symmetric());
    for (auto &f : fractureFaces) {
        auto a = points[f.corner[0]], b = points[f.corner[1]], c = points[f.corner[2]];
        auto n = unit(cross(b - a, c - a));
        lift = std::min(lift, .55 * dot(n, a));
    }
    double fit = std::min(1., .755 / (radius + lift));
    Extent placed;
    for (auto &p : points) {
        p = (p + zenith * lift) * fit;
        placed.add(p);
    }
    for (int i = 0; i < shapePlanes; ++i) {
        auto &f = fractureFaces[i];
        auto a = points[f.corner[0]], b = points[f.corner[1]], c = points[f.corner[2]];
        auto n = unit(cross(b - a, c - a));
        faces[i] = pack(n, dot(n, a));
    }
    for (int i = 0; i < shapeVertices; ++i) {
        auto [u, v, w] = fractureCuts[i];
        V3 n = unit(faces[u].xyz() + faces[v].xyz() + faces[w].xyz());
        auto p = points[i];
        vertices[i] = {pair16(p.x, p.y), pair16(p.z, width), four8(n.x, n.y, n.z, wear),
                       neighbours[i]};
    }
    bounds[0] = pack(placed.low, .425 * std::cbrt(width * depth) * fit);
    bounds[1] = pack(placed.high, lift * fit);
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
    for (auto &f : fractureFaces) {
        for (int j = 2; j < f.count; ++j) {
            *next++ = uint16_t(f.corner[0]);
            *next++ = uint16_t(f.corner[j - 1]);
            *next++ = uint16_t(f.corner[j]);
        }
    }
    return out;
}
} // namespace fly::shore
