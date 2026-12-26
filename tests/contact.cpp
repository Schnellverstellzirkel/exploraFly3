#include "contact.hpp"
#include "contact.bounds.hpp"
#include "contact.detail.hpp"
#include "contact.hull.hpp"
#include "contact.surface.hpp"
#include "contact.wedge.hpp"
#include "sweep.hpp"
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
    auto residual = [](int i, int j, double z) { return z + (i == 1 && j == 1 ? 2. : 0.); };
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

void wedge() {
    using namespace contact;
    Wedge level{};
    Interval r;
    Triangle longEdge{{-1., .5, 1.}, {5., .5, 1.}, {5., 1., 1.}};
    require(r.cast(longEdge, {0., 0., -2.}, level) && std::abs(r.low - .5) < 1.e-9,
            "edge-only contact with all vertices outside the terrain triangle");
    V3 p;
    require(level.lowest(longEdge + zenith * (-2. * r.low), p) && std::abs(p.z) < 1.e-9,
            "witness on clipped interval");
    r = {};
    V3 a{-1., 1.5, -1.};
    require(r.cast({a, a, a}, east * 4., level) && std::abs(r.low - .625) < 1.e-9 &&
                std::abs(r.high - .875) < 1.e-9,
            "both endpoints clear while crossing buried wedge");
    r = {};
    require(!r.cast(longEdge, east, level), "parallel clearance above surface");
}

double support(const Airframe &a, V3 d) {
    const auto &h = contact::shell();
    double r = -1.e6;
    for (int i = 0; i < h.pieceCount; ++i) {
        const auto &p = h.pieces[i];
        contact::Hinge hinge(p.joint);
        double angle = hinge.angle(a.actuators);
        for (int j = 0; j < p.count; ++j) {
            V3 q = h.vertices[p.vertexStart + j].position();
            r = std::max(
                r, dot(a.pose * wyvern::sweptPoint(hinge.apply(q, angle), a.boost, p.joint), d));
        }
    }
    return r;
}

void flatSweep() {
    for (double z : {0., 128.}) {
        auto t = z == 0. ? Terrain{} : flat(z);
        auto test = [&](Rotation pose, double expected, const char *label) {
            Airframe a, b;
            a.location = {0, 0, z + 10.};
            a.pose = pose;
            b = a;
            b.location = {30, 10, z};
            auto hit = sweepTerrain(t, a, b);
            require(hit && std::abs(hit.fraction - (1. - .1 * expected)) < 1.e-7, label);
            require(hit.point.z == z && hit.normal.z == 1., "horizontal plane witness");
            require(!sweepTerrain(t, a, a) && sweepTerrain(t, b, b).fraction == 0.,
                    "clear start and initial overlap");
        };
        test({}, std::hypot(wyvern::propRadius, .067), "running propeller strike");
        test(attitude(0, 0, .5 * pi), wyvern::span * .5, "starboard wing strike");
        test(attitude(0, 0, -.5 * pi), wyvern::span * .5, "port wing strike");
        test(attitude(0, 0, pi), wyvern::finTip, "inverted fin strike");
        test(attitude(0, -.5 * pi), wyvern::nose, "diving nose strike");
        test(attitude(0, .5 * pi), -wyvern::tail, "tail first strike");
        Airframe a, b;
        a.location = {0, 0, z + 6.6};
        a.pose = attitude(0, 0, rad(70));
        b = a;
        b.pose = attitude(0, 0, rad(110));
        require(!sweepTerrain(t, a, a) && !sweepTerrain(t, b, b), "clear roll endpoints");
        auto roll = sweepTerrain(t, a, b);
        require(roll && roll.fraction > 0. && roll.fraction < .5,
                "rotating tip strikes between endpoints");
        b.pose = interpolate(a.pose, b.pose, roll.fraction);
        require(std::abs(support(b, -zenith) - 6.6) < 1.e-7, "roll time vs body support");
        a.location.z = z + 8.;
        b.location.z = z + support(b, -zenith);
        a.pose = b.pose;
        auto exact = sweepTerrain(t, a, b);
        require(exact && std::abs(1. - exact.fraction) < 1.e-9, "contact at final endpoint");
        b.location.z += 1.e-5;
        require(!sweepTerrain(t, a, b), "positive clearance remains clear");
    }
}

void boostedSweep() {
    Terrain sea;
    for (double side : {-1., 1.}) {
        for (double boost : {0., 1.}) {
            Airframe a;
            a.pose = attitude(0., rad(-5.), side * rad(85.));
            a.boost = boost;
            a.actuators = {side, -.5, .2, 0., 1.};
            a.location = {0., 0., 8.};
            Airframe b = a;
            b.boost = 1.;
            b.location = {2., 2., 5.};
            auto hit = sweepTerrain(sea, a, b);
            require(hit && hit.fraction > 0. && hit.fraction < 1., "deployed wing strike");
            auto c = a;
            c.boost = std::lerp(a.boost, b.boost, hit.fraction);
            double z = std::lerp(a.location.z, b.location.z, hit.fraction);
            require(std::abs(z - support(c, -zenith)) < 1.e-7,
                    "wing sweep time matches geometric support");
        }
    }
}

void ridgeSweep() {
    auto t = flat(0.);
    for (int y = 0; y < t.height; ++y) {
        t.values[y * t.width + t.width / 2] = code(60.);
    }
    for (double sign : {-1., 1.}) {
        Airframe a, b;
        a.location = {-100. * sign, 0., 20.};
        a.pose = attitude(.5 * pi * sign, rad(7.), rad(17.));
        a.actuators = {1., -.7, .8, 0., 1.};
        b = a;
        b.location.x = 100. * sign;
        require(!sweepTerrain(t, a, a) && !sweepTerrain(t, b, b), "clear ridge endpoints");
        auto hit = sweepTerrain(t, a, b);
        V3 n{-6. * sign, 0., 1.};
        double x = (a.location.z - 60. - support(a, -n)) / 6.;
        double expected = (100. + x) / 200.;
        require(hit && std::abs(hit.fraction - expected) < 1.e-8,
                "200 m sweep over a narrow ridge");
        require(length(unit(n) - hit.normal) < 1.e-12 &&
                    std::abs(contact::ground(t, hit.point) - hit.point.z) < 1.e-7,
                "ridge witness and normal");
        b.location.z = a.location.z = 70.;
        require(!sweepTerrain(t, a, b), "clear pass over ridge");
    }
}

void detail() {
    auto t = flat(150.);
    int i = t.width / 2, j = t.height / 2;
    t.values[(j + 1) * t.width + i + 1] = code(186.);
    ContactLakes lakes;
    resident::Run run{j, i, i + 1};
    lakes.assign(t, {&run, 1});
    require(lakes.guard(i, j) == 15 && lakes.guard(i - 3, j) == 10 && lakes.guard(i, j + 2) == 3 &&
                lakes.guard(i + 3, j) == 0,
            "positive lake taps");
    contact::VertexCache cache(t, {});
    double difference = 0.;
    for (int y = 0; y < 20; ++y) {
        for (int x = 0; x < 20; ++x) {
            Point p{x * .5, y * .5, 0.};
            double rendered = erosion::ground(t, p.x, p.y, {}, .25).height;
            double linear = contact::ground(t, p);
            difference = std::max(difference, std::abs(linear - rendered));
            require(std::abs(contact::ground(t, p, cache) - rendered) < 1.e-9 &&
                        std::abs(contactHeight(t, p) - rendered) < 1.e-9,
                    "displaced triangle height");
            require(std::abs(contactHeight(t, p, {&lakes}) - linear) < 1.e-9 &&
                        std::abs(contactHeight(t, p, {nullptr, false}) - linear) < 1.e-9,
                    "lake-protected and unrefined surfaces");
        }
    }
    require(difference > .1, "synthetic slope exercises terrain displacement");
}

void camera() {
    Terrain sea;
    require(std::abs(cameraGroundLift(sea, {0, 0, 3}, {4, 7, -4}, .6) - 4.6) < 1.e-10,
            "camera above sea");
    auto ridge = flat(0.);
    for (int j = 0; j < ridge.height; ++j) {
        ridge.values[j * ridge.width + ridge.width / 2] = code(100.);
    }
    // Both adjacent eighths are clear. The actual peak is at t=9/22.
    Point a{-9., 1.5, 97.}, b{13., 1.5, 97.};
    ContactSurface linear{nullptr, false};
    double lift = cameraGroundLift(ridge, a, b, .6, linear);
    require(std::abs(lift - 3.6 * 22. / 9.) < 1.e-9, "hidden ridge crossing");
    require(cameraGroundLift(ridge, a, a, .6, linear) == 0., "degenerate camera path");
    auto saddle = flat(0., 2);
    saddle.values = {code(100.), code(0.), code(0.), code(100.)};
    saddle.origin = {0x1p28, -0x1p28};
    Point c = saddle.origin + V3{2.5, 0., 80.}, d = saddle.origin + V3{0., 2.5, 80.};
    require(std::abs(cameraGroundLift(saddle, c, d, 0., linear) - 2.5) < 1.e-9 &&
                std::abs(cameraGroundLift(saddle, d, c, 0., linear) - 2.5) < 1.e-9,
            "diagonal-only obstruction");
}

void recovery() {
    Terrain sea;
    Airframe a;
    a.pose = attitude(rad(104.), rad(-26.), rad(75.));
    Impact hit{.4, {548., -333., 0.}, zenith};
    auto ocean = safeRecovery(sea, a, hit);
    require(length(ocean.point - (hit.point + zenith * 300.)) < 1.e-9 &&
                std::abs(ocean.yaw - rad(104.)) < 1.e-9 && ocean.slope == 0.,
            "ocean restart keeps position and course");
    auto field = flat(100., 300);
    a.pose = {};
    hit.point = {0., 0., 100.};
    for (int y = 180; y < 195; ++y) {
        for (int x = 0; x < field.width; ++x) {
            field.values[y * field.width + x] = code(900.);
        }
    }
    auto safe = safeLaunch(field, hit.point, 0.);
    require(safe.z >= 990. && safe.x == 0. && safe.y == 0., "forward corridor detects cliff");
    auto escape = safeRecovery(field, a, hit);
    require(escape.point.z >= 400. && escape.point.z <= 450. && std::abs(escape.yaw) > rad(75.),
            "turn to avoid immediate wall");
    for (int i = 0; i < 100; ++i) {
        Point p = escape.point + orientation(escape.yaw, escape.slope).forward * (i * 11.);
        require(p.z > contactHeight(field, p) + 60., "recovery clears terrain");
    }
    // A steep enclosed crater has no 300 m exit. Raising the aircraft
    // enough to clear the rim takes priority over an unsafe instant restart.
    for (int y = 0; y < field.height; ++y) {
        for (int x = 0; x < field.width; ++x) {
            if (std::hypot(x - 150, y - 150) > 30.) {
                field.values[y * field.width + x] = code(900.);
            }
        }
    }
    auto basin = safeRecovery(field, a, hit);
    require(basin.point.z > 900. && std::hypot(basin.point.x, basin.point.y) <= 64.0001,
            "closed basin fallback remains nearby");
}
} // namespace

int main() {
    surface();
    shape();
    bounds();
    wedge();
    flatSweep();
    boostedSweep();
    ridgeSweep();
    detail();
    camera();
    recovery();
}
