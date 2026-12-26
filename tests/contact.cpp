#include "contact.hpp"
#include "contact.bounds.hpp"
#include "contact.hull.hpp"
#include "contact.surface.hpp"
#include "wyvern.hpp"
#include <cstdio>
#include <cstdlib>

using namespace fly;

namespace {
void require(bool ok, const char *what) {
    if (!ok) {
        std::fprintf(stderr, "Contact failed · %s\n", what);
        std::exit(1);
    }
}

uint16_t code(double z) {
    return uint16_t(std::round((128. + z) * 16.));
}

Terrain flat(double z, int n = 48) {
    Terrain t;
    t.origin = {-gridStep * n / 2, -gridStep * n / 2, 0};
    t.width = t.height = n;
    t.values.assign(n * n, code(z));
    return t;
}

void surface() {
    Terrain t = flat(0., 2);
    t.values = {code(50), code(130), code(90), code(250)};
    t.origin = {0x1p28, -0x1p28};
    auto p = [&](double x, double y) { return t.origin + V3{x, y, 0}; };
    double maxError = 0.;
    for (int y = 0; y < 40; ++y) {
        for (int x = 0; x < 40; ++x) {
            double u = x * .25, v = y * .25;
            double s = u / contact::spacing - std::floor(u / contact::spacing);
            double r = v / contact::spacing - std::floor(v / contact::spacing);
            double expected = t.ground(p(u, v)) +
                              80. * (std::min(s, r) - s * r) / (contact::cuts * contact::cuts);
            maxError = std::max(maxError, std::abs(contact::ground(t, p(u, v)) - expected));
        }
    }
    require(maxError < 1.e-10, "render triangle interpolation");
    auto residual = [](int i, int j) { return i == 1 && j == 1 ? 2. : 0.; };
    require(std::abs(contact::ground(t, p(1.25, 1.25), residual) -
                     contact::ground(t, p(1.25, 1.25)) - 1.) < 1.e-12,
            "optional fine vertex residual");
    require(contact::ground(t, p(10., 0)) == 0. && contact::ground(t, p(0, -1.)) == 0.,
            "sea outside atlas");
    auto c = contact::Patch(t, 0, 0).cell(1, 2);
    for (bool lower : {false, true}) {
        V3 n = c.normal(lower);
        double x = lower ? 2. : .5;
        auto tangent = [&](V3 axis) {
            V3 d = axis * .01;
            return d + zenith * (c.height(x + d.x, 1. + d.y) - c.height(x, 1.));
        };
        require(n.z > 0 && std::abs(length(n) - 1.) < 1.e-12 &&
                    std::abs(dot(n, tangent(east))) < 1.e-12 &&
                    std::abs(dot(n, tangent(north))) < 1.e-12,
                "upward face normal");
    }
    std::printf("Finest terrain faces · %g m spacing · maximum error %.3g m\n", contact::spacing,
                maxError);
}

void shape() {
    const auto &h = contact::shell();
    int vertices = 0, faces = 0;
    double radius = 0., port = 0., starboard = 0., nose = 0., fin = 0., prop = 0.;
    unsigned joints = 0;
    for (int i = 0; i < h.pieceCount; ++i) {
        const auto &piece = h.pieces[i];
        require(vertices == piece.vertexStart && faces == piece.faceStart && piece.count &&
                    piece.faces && piece.count <= contact::Hull::pieceLimit,
                "packed shell indices");
        contact::Hinge hinge(piece.joint);
        require(piece.radius <= contact::Hull::radius &&
                    (piece.joint ? piece.reach > 0. : piece.reach == 0.),
                "rotation bounds");
        joints |= 1U << piece.joint;
        auto at = h.vertices.data() + vertices;
        for (int j = 0; j < piece.count; ++j) {
            V3 v = at[j].position();
            V3 d = v - piece.centre;
            require(std::abs(d.x) <= piece.extent.x && std::abs(d.y) <= piece.extent.y &&
                        std::abs(d.z) <= piece.extent.z,
                    "component bounds");
            for (double s : {-1., 0., 1.}) {
                double angle = hinge.angle({s, s, s, 0., std::abs(s)});
                V3 p = hinge.apply(v, angle);
                V3 delta = p - h.centre;
                require(length(p) <= piece.radius + 1.e-10 &&
                            std::abs(delta.x) <= h.extent.x + 1.e-10 &&
                            std::abs(delta.y) <= h.extent.y + 1.e-10 &&
                            std::abs(delta.z) <= h.extent.z + 1.e-10,
                        "rotated panel inside sweep bounds");
                radius = std::max(radius, length(p));
                if (!s) {
                    port = std::min(port, p.x);
                    starboard = std::max(starboard, p.x);
                    nose = std::max(nose, p.y);
                    fin = std::max(fin, p.z);
                    prop = std::max(prop, -p.z);
                }
            }
        }
        for (int j = 0; j < piece.faces; ++j) {
            auto f = h.faces[faces + j];
            require(std::max({f.a, f.b, f.c}) < piece.count, "triangle within component");
            V3 a = at[f.a].position(), b = at[f.b].position(), c = at[f.c].position();
            require(norm2(cross(b - a, c - a)) > 1.e-18, "nondegenerate contact face");
        }
        vertices += piece.count;
        faces += piece.faces;
    }
    require(radius < contact::Hull::radius && h.vertexCount == vertices && h.faceCount == faces,
            "broad sweep encloses the whole aircraft");
    require(std::abs(port + .5 * wyvern::span) < 1.e-6 &&
                std::abs(starboard - .5 * wyvern::span) < 1.e-6 &&
                std::abs(nose - wyvern::nose) < 1.e-6 && std::abs(fin - wyvern::finTip) < 1.e-6 &&
                std::abs(prop - wyvern::propRadius) < .002,
            "Wyvern dimensions and rotor tip reach");
    require(joints == (511U << 10 | 1U), "nine moving controls and fixed surfaces");
    std::printf("Contact shell · %d pieces · %d faces · radius %.4f m\n", h.pieceCount, faces,
                radius);
}

void bounds() {
    using namespace contact;
    Terrain t = flat(120., 4);
    auto b = Bounds::sweep({10, 10}, {20, 20}, 2.);
    auto r = relief(t, b);
    require(r.flat && r.high == 120., "flat plateau shortcut");
    t.values.back() = code(200.);
    r = relief(t, b);
    require(!r.flat && r.high == 200., "coarse corner in sweep");

    struct Detail {
        double maxOffset = 1.5;
    };

    r = relief(t, b, Detail{});
    require(!r.flat && r.high == 201.5, "bound includes fine terrain residual");
    r = relief(t, Bounds::sweep({0, 0}, {1, 1}, 2.));
    require(!r.flat && r.high == 120., "dry atlas edge includes exterior ocean");
    for (double s : {-1., 1.}) {
        auto far = Bounds::sweep({0x1p43 * s, 20}, {0x1p43 * s, 20}, 8.);
        require(!Footprint::cover(t, far) && relief(t, far).high == 0., "distant ocean");
    }
    t = flat(-85., 4);
    t.values.front() = code(-2.);
    r = relief(t, b);
    require(r.flat && r.high == 0. && relief(Terrain{}, b).high == 0.,
            "submerged and empty terrain");
}
} // namespace

int main() {
    surface();
    shape();
    bounds();
}
