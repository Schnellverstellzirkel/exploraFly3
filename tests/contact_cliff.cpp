#include "contact.cliff.cast.hpp"
#include "contact.cliff.ray.hpp"
#include <cstdio>
#include <cstdlib>

using namespace fly;
using namespace fly::contact;

namespace {
void require(bool ok, const char *description) {
    if (!ok) {
        std::fprintf(stderr, "Cliff contact failed · %s\n", description);
        std::exit(1);
    }
}

constexpr double centre = 160.;
constexpr double crest = 1000.;
constexpr double grade = 4.;
constexpr V3 anchor{centre, centre, crest};

struct Wall {
    Terrain field;
    joint::Charts charts;
    ContactLakes lakes;
    ContactSurface surface{&lakes};

    Wall() {
        field.origin = {0x1p28 + .5, -0x1p28 + .25};
        field.width = field.height = 33;
        for (int j = 0; j < field.height; ++j) {
            for (int i = 0; i < field.width; ++i) {
                auto z = crest + grade * (i * gridStep - centre);
                field.values.push_back(uint16_t(16 * (z + 128.)));
            }
        }
        expose();
    }

    void expose() {
        auto m = std::make_shared<joint::Exposure>();
        m->charts = &charts;
        m->gain = {1., 0., 0.};
        m->grid[0].assign(joint::Exposure::stride * joint::Exposure::stride, 255);
        lakes.cliffs = m;
    }

    // Make a single reversed wall with an open pocket below. Undo the
    // chart's dip near this wall so the prescribed east slip depends
    // only on elevation. The remainder of the chart wraps periodically.
    void fold() {
        auto p = anchor - V3{.5 * regionWidth, .5 * regionWidth};
        double u = dot(p, joint::U);
        int x0 = int(std::floor(u + .052407779 * p.z));
        int y0 = int(std::floor(.787 * p.z - .616 * u));
        for (int j = y0 - 128; j < y0 + 128; ++j) {
            for (int i = x0 - 128; i < x0 + 128; ++i) {
                double z = (j + .616 * i) / (.787 + .616 * .052407779);
                auto q = std::clamp(z - crest - 3.5, -3.25, 3.25);
                charts.values[(j & 255) * 256 + (i & 255)] = {int16_t(std::lround(8192 * q)), 0};
            }
        }
        expose();
    }
};

void chartBounds(const joint::Charts &charts) {
    auto limits = std::make_unique<cliff::Limits>(charts);
    uint32_t seed = 1987331u;
    auto random = [&] {
        seed = 1664525u * seed + 1013904223u;
        return (seed + .5) / 4294967296.;
    };
    constexpr V3 origin{.5 * regionWidth, .5 * regionWidth};
    V3 gain = joint::Exposure{}.gain;
    for (int k = 0; k < 4096; ++k) {
        double x = 1.e6 * (random() - .5), y = 1.e6 * (random() - .5);
        double length = std::ldexp(1., k % 16 - 4);
        double w = length * random(), h = length * random();
        auto interval = limits->sample(k & 1, {x, x + w}, {y, y + h});
        for (auto u : {x, x + w * random(), x + w}) {
            for (auto v : {y, y + h * random(), y + h}) {
                double code = charts.sample(u, v, k & 1);
                require(code >= interval.lo - 1.e-10 && code <= interval.hi + 1.e-10,
                        "bilinear range across wrapped chart boundaries");
            }
        }

        // Test a varying mask across both dependent shears, including
        // samples snapped to a wholly pinned boundary.
        cliff::Node a{{random() * regionWidth, random() * regionWidth, 3500. * random()},
                      k & 1 ? 0. : random()};
        cliff::Node b{a.p + V3{2.5, 0., 2.5 * random()}, k & 1 ? 0. : random()};
        cliff::Node c{a.p + V3{2.5, 2.5, 2.5 * random()}, random()};
        cliff::Strip s{a, b, c};
        auto box = s.bound(*limits, origin, gain);
        for (int i = 0; i <= s.n; ++i) {
            for (int j : {0, int((s.n - i + 1) * random()), s.n - i}) {
                auto p = s.at(i, j);
                auto q = origin + joint::move(charts, p.p - origin, gain * p.w);
                require(cliff::overlaps(box, {q, q}), "conservative chained slip bounds");
            }
        }
    }
}

// A collapsed edge can leave three samples on a single line. They
// become an overlapping flap after nonlinear deformation. Check each
// pinned corner combination on both sides of the height thresholds.
void surfacePartition() {
    constexpr double levels[] = {-22.5, -5.5, -2.5, 0., .25, 2.5, 2.51, 5., 15.};
    for (double z : levels) {
        for (double h : levels) {
            for (int mask = 0; mask < 8; ++mask) {
                cliff::Node a{{0., 0., 0.}, double(mask & 1)};
                cliff::Node b{{2.5, 0., z}, double((mask >> 1) & 1)};
                cliff::Node c{{2.5, 2.5, h}, double(mask >> 2)};
                double area = 0.;
                int count = 0;
                cliff::split(a, b, c, [&](cliff::Strip t) {
                    double face = cross(t.b.p - t.a.p, t.c.p - t.a.p).z;
                    require(face > 1.e-10, "pre-slip winding and nondegenerate area");
                    area += face;
                    ++count;
                });
                auto intervals = [](cliff::Node p, cliff::Node q) {
                    return p.w + q.w > 0.
                               ? std::max(1, int(std::ceil(std::abs(q.p.z - p.p.z) / 2.5)))
                               : 1;
                };
                require(count == intervals(a, b) + intervals(b, c) + intervals(c, a) - 2,
                        "shared edge interval count");
                require(std::abs(area - 6.25) < 1.e-10, "conserve horizontal area before slip");
            }
        }
    }
}

void finite() {
    // All vertices miss the opposite footprint. Only two long edges
    // meet. Then repeat with a coplanar sweep past a vertical wall.
    Triangle a{{-5., 0., 1.}, {5., 0., 1.}, {0., .1, 1.}};
    Triangle b{{0., -5., 0.}, {0., 5., 0.}, {.1, 0., 0.}};
    cliff::Rock rock(b);
    auto p = a + (-b.a);
    Interval t;
    require(rock.cast(Envelope(p, p + zenith * -2., cushion), t) &&
                std::abs(t.low - .5) < 1.e-7 && std::abs(t.high - .5) < 1.e-7,
            "finite edge crossing through a ceiling");
    t = {};
    auto coplanar = p + V3{-8., 0., -1.};
    require(rock.cast(Envelope(coplanar, coplanar + east * 8., cushion), t) &&
                std::abs(t.low - .375) < 1.e-7,
            "coplanar transverse edge crossing");
    t = {};
    require(!rock.cast(Envelope(p + zenith * -2., p + zenith * -3., cushion), t),
            "air under a ledge");
}

// Independent pose evaluation, with the control hinge moving before
// the wing-sweep blend. A translated sloping plane has closed-form
// first contact at the maximum support in its opposite normal.
double support(const Airframe &a, const Airframe &b, double t) {
    double best = 0.;
    const auto &h = shell();
    auto q = interpolate(a.pose, b.pose, t);
    for (int i = 0; i < h.pieceCount; ++i) {
        const auto &p = h.pieces[i];
        Hinge hinge(p.joint);
        double angle = std::lerp(hinge.angle(a.actuators), hinge.angle(b.actuators), t);
        for (int j = 0; j < p.count; ++j) {
            auto v = hinge.apply(h.vertices[p.vertexStart + j].position(), angle);
            auto world = q * wyvern::sweptPoint(v, std::lerp(a.boost, b.boost, t), p.joint);
            best = std::max(best, dot(world, {grade, 0., -1.}));
        }
    }
    return best;
}

void planeShift(Wall &wall) {
    wall.charts.values.fill({16384, -8192});
    auto &field = wall.field;
    auto surface = wall.surface;
    double dx = (joint::dualV.x * 16384. - joint::dualU.x * 8192.) * (4. / 32767.);
    Point origin = field.origin + anchor - zenith * (grade * dx);
    auto h = contactHeight(field, origin, surface);
    require(std::abs(h - origin.z) < 1.e-7, "oblique chart shift");
    require(contactHeight(field, origin, {&wall.lakes, false}) == crest, "ordinary relief");
    auto target = origin - east * 10. + zenith * 10.;
    auto eye = origin + east * 10.;
    auto lift = cameraGroundLift(field, target, eye, .6, surface);
    require(std::abs(lift - (grade * 10. + .6)) < 1.e-6, "projected face clearance");
    auto stored = wall.lakes.cliffs;
    auto pinned = std::make_shared<joint::Exposure>();
    pinned->charts = &wall.charts;
    wall.lakes.cliffs = pinned;
    Point nominal = field.origin + anchor;
    auto aim = nominal - east * 10. + zenith * 10.;
    auto desired = nominal + east * 10.;
    auto bare = cameraGroundEye(field, aim, desired, .6);
    require(std::abs(bare.z - crest - (grade * 10. + .6)) < 1.e-6, "ordinary camera lift");
    auto adjusted = cameraGroundEye(field, aim, desired, .6, surface);
    auto clear = cliff::probe(field, surface, aim - field.origin, adjusted - field.origin, .19);
    require(clear.end == 1., "lens clearance on a pinned steep face");
    wall.lakes.cliffs = stored;
    double error = 0.;
    for (int i = 0; i < 4; ++i) {
        Airframe a, b;
        a.pose = attitude(rad(i * 35.), .07, -.15);
        b.pose = a.pose * spin(V3{.03 * i, .06 * i, -.02 * i});
        b.boost = .12 * i;
        b.actuators = {.2 * i, -.23 * i, -.11 * i, 0., .33 * i};
        constexpr double t = .451;
        double drop = 1. + 5. * i;
        a.location = origin + zenith * (support(a, b, t) + drop * t);
        b.location = a.location - zenith * drop;
        auto hit = sweepTerrain(field, a, b, surface);
        require(hit && hit.fraction <= t + 1.e-6, "early tilted-plane contact");
        auto v = hit.point - origin;
        require(std::abs(v.z - grade * v.x) < 1.e-6 &&
                    dot(hit.normal, unit({-grade, 0., 1.})) > .999999,
                "tilted-plane witness");
        error = std::max(error, t - hit.fraction);
    }
    std::printf("Translated rock · maximum first-contact fraction error %.3g\n", error);
    require(error < 1.e-4, "tight rotation and boost envelope");
}

void pocket(Wall &wall) {
    wall.fold();
    auto &field = wall.field;
    auto surface = wall.surface;
    Point column = field.origin + anchor + V3{.4, 0., -4.};
    double floor = contactHeight(field, column, surface);
    double top = contactHeight(field, column + zenith * 30., surface);
    require(floor < crest - 10. && top > crest + 12., "three elevation crossings");
    auto target = column - 17. * east;
    auto clear = cameraGroundEye(field, target, column, .6, surface);
    require(norm2(clear - column) == 0., "unobstructed boom under the shelf");
    auto eye = column + 5. * east;
    for (double offset : {17., 4.}) {
        auto aim = column - offset * east;
        auto adjusted = cameraGroundEye(field, aim, eye, .6, surface);
        require(length(adjusted - aim) >= Hull::radius + 1., "external camera away from shell");
        auto a = aim - field.origin, b = adjusted - field.origin;
        auto safe = cliff::probe(field, surface, a, b, .599);
        require(safe.end == 1., "boom path clears solid rock");
    }
    Airframe a;
    a.location = column - 7. * east;
    require(!sweepTerrain(field, a, a, surface), "empty pocket under overhang");
    require(bool(sweepTerrain(field, a, a)), "unwarped surface fills the pocket");
    auto b = a;
    b.location.z += 13.;
    auto hit = sweepTerrain(field, a, b, surface);
    require(hit && hit.fraction > 0. && hit.normal.z < -.5, "wing hits underside");
    std::printf("Open pocket · floor %.3f roof %.3f top %.3f m · underside normal %.5f\n",
                floor, hit.point.z, top, hit.normal.z);
    auto prior = a;
    prior.location.z = std::lerp(a.location.z, b.location.z, hit.fraction) - .001;
    require(!sweepTerrain(field, prior, prior, surface), "one millimetre before impact");
    prior.location.z += .002;
    require(bool(sweepTerrain(field, prior, prior, surface)), "one millimetre after impact");
    a.location += east * 22.;
    require(sweepTerrain(field, a, a, surface).fraction == 0., "fully buried restart");
    auto r = safeRecovery(field, prior, hit, surface);
    a.location = r.point;
    a.pose = attitude(r.yaw, r.slope);
    require(!sweepTerrain(field, a, a, surface), "clear recovery");
    a.location = safeLaunch(field, hit.point, pi * .5, surface);
    require(!sweepTerrain(field, a, a, surface), "clear launch");
}

} // namespace

int main() {
    surfacePartition();
    finite();
    Wall wall;
    chartBounds(wall.charts);
    planeShift(wall);
    pocket(wall);
}
