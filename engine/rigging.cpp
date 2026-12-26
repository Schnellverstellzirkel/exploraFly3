#include "rigging.hpp"
#include "foil.hpp"

namespace fly::wyvern {
namespace {
struct Coating {
    Finish material;
    float code = 0;
    float ao = 1;
};

constexpr Coating skyPaint{paint, 0}, deckPaint{paint, 1}, enamel{paint, 2}, oxide{paint, 3},
    satin{paint, 4}, rubber{paint, 8}, seatRing{dark, 0, .51}, well{dark, 0, .045};
// As in rigging.glsl, +/-1 and 2 are steady position lights. The others are off.
constexpr Coating rear{beacon, 2}, clear{beacon, 3}, ruby{beacon, 4}, emerald{beacon, 5},
    amber{beacon, 6}, blue{beacon, 7};

struct Ring {
    double station, radius;
};

// Revolve a small turned part. Each closed ring needs N vertices and a
// pole needs one. A reversing meridian makes a socket with an inner wall.
// Centreline tangent changes are bisected in the axial/radial plane.
template <int N = 8>
void turn(Builder &b, Coating finish, V3 p, V3 direction, std::initializer_list<Ring> profile,
          double aspect = 1.) {
    static const auto circle = [] {
        std::array<V3, N> rim;
        for (int i = 0; i != N; ++i) {
            double t = (2 * pi / N) * i;
            rim[i] = {std::sin(t), std::cos(t), 0};
        }
        return rim;
    }();
    V3 axis = unit(direction);
    V3 right = std::abs(axis.x) < .9 ? east : north;
    right = unit(right - dot(right, axis) * axis);
    V3 up = cross(right, axis);
    auto tangent = [](Ring a, Ring c) {
        return unit({c.station - a.station, c.radius - a.radius, 0});
    };
    uint32_t previous = 0;
    for (auto r = profile.begin(); r != profile.end(); ++r) {
        uint32_t base = b.vertices.size();
        V3 centre = p + axis * r->station;
        auto emit = [&](V3 at, V3 normal, V3 q) {
            // Optical surfaces carry Cartesian aperture coordinates. There
            // is no azimuth seam, even on a triangle incident to a pole.
            b.vertices.push_back({pack(at, finish.material),
                                  pack(normal, finish.ao),
                                  {float(q.x), float(q.y), b.part, finish.code}});
        };
        bool start = r == profile.begin();
        if (r->radius == 0) {
            emit(centre, start ? -axis : axis, {});
        } else {
            V3 t{};
            if (!start) {
                t += tangent(r[-1], *r);
            }
            if (r + 1 != profile.end()) {
                t += tangent(*r, r[1]);
            }
            for (int i = 0; i < N; ++i) {
                V3 q = circle[i];
                V3 point = centre + r->radius * (right * q.x + (aspect * q.y) * up);
                V3 normal = t.x * (q.x * right + (q.y / aspect) * up) - axis * t.y;
                emit(point, unit(normal), q * r->radius);
            }
        }
        if (!start) {
            for (int i = 0; i < N; ++i) {
                auto j = (i + 1) % N;
                if (r[-1].radius > 0) {
                    b.indices.push_back(previous + i);
                    b.indices.push_back(previous + j);
                    b.indices.push_back(r->radius > 0 ? base + j : base);
                }
                if (r->radius > 0) {
                    b.indices.push_back(r[-1].radius > 0 ? previous + i : previous);
                    b.indices.push_back(base + j);
                    b.indices.push_back(base + i);
                }
            }
        }
        previous = base;
    }
}

double height(Section s, double y, double side) {
    double f = std::clamp((s.leading - y) / s.chord(), 0., 1.);
    return s.level + s.chord() * (side * halfThickness(f, s.thickness) +
                                  4 * s.camber * f * (1 - f) + (.3 - f) * std::tan(s.incidence));
}

struct Whip {
    static constexpr double y = -2.665;
    V3 base{0, y, hullSection(y).z};
    V3 axis = unit({0, -.215, 1});
    static constexpr Ring lower{.110, .0073}, upper{.577, .0032};
};

// VHF whip on a resin socket with a compression nut, just abaft the
// upper identification light. Its base and light follow the spine.
void dorsal(Builder &b, bool prefiltered) {
    Whip whip;
    V3 p = whip.base, axis = whip.axis;
    turn<12>(b, seatRing, p, axis, {{-.018, .052}, {.005, .053}, {.006, .049}}, 1.42);
    turn<12>(b, deckPaint, p, axis, {{-.001, .051}, {.009, .052}, {.016, .043}, {.019, .024}},
             1.42);
    turn(b, rubber, p, axis,
         {{.012, .025}, {.026, .025}, {.036, .019}, {.058, .019}, {.065, .014}});
    turn<6>(b, oxide, p, axis, {{.058, .012}, {.061, .017}, {.079, .017}, {.081, .011}});
    if (prefiltered) {
        turn(b, enamel, p, axis, {{.079, .012}, {.092, .010}, whip.lower, {.1101, 0}});
    } else {
        turn(b, enamel, p, axis, {{.079, .012}, {.092, .010}, whip.lower, whip.upper, {.580, 0}});
    }
    for (double offset : {-.055, .055}) {
        turn<6>(b, satin, p + offset * unit(cross(east, axis)), axis,
                {{.010, .005}, {.017, .005}, {.018, 0}});
    }
    constexpr double lightY = -2.385;
    p = {0, lightY, hullSection(lightY).z};
    axis = unit({0, -.116, 1});
    turn<16>(b, deckPaint, p, axis, {{-.014, .055}, {.005, .054}, {.013, .044}, {.013, .038}},
             1.33);
    turn<16>(b, seatRing, p, axis, {{.011, .041}, {.016, .040}, {.016, .035}}, 1.33);
    turn<16>(b, clear, p, axis, {{.016, .035}, {.029, .031}, {.040, .018}, {.043, 0}}, 1.33);
}

// Pressure head beneath the port roundel. A hollow tip, lip and recessed
// bore give the correct outline even when viewed down its axis.
void pitot(Builder &b) {
    constexpr double x = -4.76, y = -.034;
    V3 p{x, y, height(wingSection(x), y, -1)};
    V3 stem = unit({0, .078, -1});
    turn(b, satin, p, stem, {{-.010, .045}, {.004, .045}, {.009, .037}, {.010, .026}}, 1.73);
    turn(b, enamel, p, stem, {{.006, .025}, {.028, .021}, {.178, .014}, {.211, .014}}, 1.84);
    V3 head = p + stem * .208;
    turn(b, enamel, head, north, {{-.051, 0}, {-.037, .014}, {-.008, .019}, {.096, .015}});
    turn(b, oxide, head, north, {{.095, .015}, {.099, .017}, {.123, .017}, {.126, .013}});
    turn<10>(b, {steel}, head, north,
             {{.122, .013}, {.190, .013}, {.210, .009}, {.277, .008}, {.279, .007}, {.279, .0045}});
    turn<10>(b, well, head, north, {{.279, .0045}, {.244, .0045}, {.243, 0}});
}

// The twin T aerials visible under the fixed tailplane on WN334 and VZ749.
void altimeter(Builder &b, double side) {
    double x = side * 1.72;
    V3 h = horizontalTail(x);
    Section foil{h.x, h.y, h.z, .098, 0., rad(-.8)};
    constexpr double y = -6.19;
    V3 p{x, y, height(foil, y, -1)};
    turn(b, skyPaint, p, -zenith, {{-.014, .034}, {.009, .034}, {.014, .016}}, 1.54);
    turn<6>(b, enamel, p, -zenith, {{.009, .016}, {.031, .014}, {.036, .009}, {.148, .008}});
    p -= zenith * .148;
    turn<6>(b, enamel, p, north, {{-.149, 0}, {-.146, .007}, {.146, .007}, {.149, 0}});
    turn<6>(b, oxide, p, north, {{-.024, .006}, {-.020, .012}, {.020, .012}, {.024, .006}});
}

// The rear light and its separate, smaller, low-intensity resin lamp
// sit below the rudder. Keep both caps within the overall length.
void aft(Builder &b) {
    constexpr double z = .385;
    V3 p{0, verticalTail(z).y, z};
    turn<16>(b, skyPaint, p, -north, {{-.167, 0}, {-.100, .030}, {-.042, .039}, {0, .038}}, 1.16);
    turn<16>(b, oxide, p, -north, {{-.003, .039}, {.006, .039}, {.009, .029}}, 1.16);
    turn<16>(b, rear, p, -north, {{.009, .029}, {.020, .027}, {.029, .016}, {.032, 0}}, 1.16);
    p.z -= .063;
    turn(b, skyPaint, p, -north, {{-.109, 0}, {-.075, .014}, {.009, .017}, {.012, .011}});
    turn(b, clear, p, -north, {{.012, .011}, {.016, .009}, {.017, 0}});
}

// Aft fairing above each inboard flap, visible beyond the trailing edge.
void canoe(Builder &b, double side) {
    double x = side * 2.15;
    auto s = wingSection(x);
    double y = s.trailing + 1.065;
    V3 p{x, y, height(s, y, 1) - .019};
    V3 end{x, s.trailing - .246, height(s, s.trailing, 1) - .012};
    double len = fly::length(end - p);
    turn(b, deckPaint, p, end - p,
         {{0, 0},
          {.057, .032},
          {.19, .049},
          {len - .34, .058},
          {len - .21, .054},
          {len - .064, .030},
          {len - .013, .012},
          {len, 0}},
         1.45);
}

// The coloured cover wraps the leading edge. Evaluate the same continuous
// airfoil chart as the wing, including its taper, local incidence and twist.
void wingLights(Builder &b, double side) {
    constexpr int arc = 10, spanwise = 4;
    constexpr double bulbX = 6.423;
    auto cap = [&](double u, double v, double inset, double depth) {
        double x = bulbX + (v - .5) * (.2 - 2 * inset);
        auto s = wingSection(x);
        double t = (u - .5) * 2;
        double du = (.143 - .056 * v) * (1. - 4.8 * inset);
        V3 p = s.point(side * x, .5 + du * t);
        p.y += depth * std::cos(.5 * pi * t);
        p.z -= depth * std::sin(.5 * pi * t);
        return p;
    };
    // Close all four edges with one continuous rolled channel. Share
    // the inner perimeter exactly with the glass rather than overlapping
    // two shallow sheets and depending on depth precision at grazes.
    constexpr int perimeter = 2 * (arc + spanwise);
    b.patch(
        dark, perimeter, 2,
        [&](double edge, double t) {
            double a = perimeter * (edge - std::floor(edge));
            double u = std::clamp(std::min(a, 2 * arc + spanwise - a) / arc, 0., 1.);
            double v = std::clamp(std::min(a - arc, perimeter - a) / spanwise, 0., 1.);
            double k = 1. - t;
            return cap(u, v, .008 * t * t, .004 - .012 * k * k * k);
        },
        side > 0, true);
    size_t start = b.vertices.size();
    b.detail = float(side);
    b.patch(
        beacon, arc, spanwise,
        [&](double u, double v) {
            double d = .004 + .004 * std::sin(pi * u) * std::sin(pi * v);
            return cap(u, v, .008, d);
        },
        side > 0);
    b.detail = 0;
    V3 bulb = wingSection(bulbX).point(side * bulbX, .5) - .069 * north;
    for (size_t i = start; i < b.vertices.size(); ++i) {
        auto &q = b.vertices[i];
        q.param.x = float(q.point.y - bulb.y);
        q.param.y = float(q.point.z - bulb.z);
    }
    // Flush top formation light and the narrow aft-facing resin lamp.
    double x = side * 6.56;
    double y = -.033;
    V3 p{x, y, height(wingSection(x), y, 1)};
    V3 normal = unit({side * .14, -.055, 1});
    turn(b, deckPaint, p, normal, {{-.013, .028}, {.004, .029}, {.008, .022}}, 2.49);
    turn(b, blue, p, normal, {{.008, .022}, {.013, .019}, {.017, 0}}, 2.49);
    x = side * 6.43;
    auto s = wingSection(x);
    p = {x, s.trailing, height(s, s.trailing, -1)};
    turn(b, skyPaint, p, -north, {{-.224, 0}, {-.13, .018}, {.024, .018}, {.033, .013}});
    turn(b, clear, p, -north, {{.033, .013}, {.037, .010}, {.038, 0}});
}

// Apertures lie on the elliptical body. A chordal approximation on a
// tangent plane would leave the outside edges floating clear of the skin.
void belly(Builder &b) {
    auto port = [&](double x, double y, double r, Coating finish) {
        auto body = [](double x0, double y0) {
            auto d = hullSection(y0);
            double s = x0 / d.x, c = std::sqrt(std::max(1e-12, 1. - s * s));
            double radius = .5 * (d.z - d.y);
            struct Surface {
                double height, slope;
            };
            return Surface{d.y + radius * (1. - c), radius * s / (d.x * c)};
        };
        uint32_t start = b.vertices.size();
        V3 p{x, y, 0};
        if (finish.material == beacon) {
            turn<12>(b, oxide, p, -zenith,
                     {{-.004, r}, {.004, r}, {.007, .88 * r}, {.006, .78 * r}});
            turn<12>(b, finish, p, -zenith, {{.006, .78 * r}, {.008, .62 * r}, {.009, 0}});
        } else {
            // F24 camera covers stay in place on this airframe. Use more
            // than one radial step to follow the fuselage underneath.
            turn<20>(b, seatRing, p, -zenith, {{-.004, r}, {.002, r - .003}});
            turn<20>(
                b, finish, p, -zenith,
                {{.002, r - .003}, {.003, r - .005}, {.003, .63 * r}, {.003, .31 * r}, {.003, 0}});
        }
        for (size_t i = start; i < b.vertices.size(); ++i) {
            auto &v = b.vertices[i];
            V3 q = v.point.xyz();
            auto d = body(q.x, q.y);
            constexpr double h = .0005;
            double dy = (body(q.x, q.y + h).height - body(q.x, q.y - h).height) / (2 * h);
            V3 n = v.normal.xyz();
            v.point.z += float(d.height);
            v.normal = pack(unit({n.x - d.slope * n.z, n.y - dy * n.z, n.z}), v.normal.w);
        }
    };
    port(0, -3.50, .150, skyPaint);
    port(0, -4.075, .150, skyPaint);
    port(0, -3.718, .051, amber);
    port(-.064, -3.84, .051, ruby);
    port(.064, -3.84, .051, emerald);
}

// The static pair is separate from the pressure head. Obtain the
// mounting tangent from the body, including longitudinal taper.
void staticPorts(Builder &b, double side) {
    constexpr double y = -3.766, z = .534, h = .0005;
    double dy = (halfHull(y + h, z) - halfHull(y - h, z)) / (2 * h);
    double dz = (halfHull(y, z + h) - halfHull(y, z - h)) / (2 * h);
    V3 p{side * halfHull(y, z), y, z};
    V3 n = unit({side, -dy, -dz});
    turn<10>(b, skyPaint, p, n, {{-.004, .033}, {.002, .033}, {.003, .026}, {.003, 0}}, 1.23);
    V3 axis = unit(north - n * dot(north, n));
    for (double d : {-.011, .011}) {
        turn<6>(b, well, p + d * axis, n, {{.002, .003}, {.0035, .003}, {.0035, 0}});
    }
}
} // namespace

void rigging(Builder &b, bool prefiltered) {
    float part = b.part, detail = b.detail, occlusion = b.occlusion;
    b.part = b.detail = 0;
    b.occlusion = 1;
    dorsal(b, prefiltered);
    pitot(b);
    aft(b);
    for (double side : {-1., 1.}) {
        altimeter(b, side);
        canoe(b, side);
        wingLights(b, side);
        staticPorts(b, side);
    }
    belly(b);
    b.part = part;
    b.detail = detail;
    b.occlusion = occlusion;
}

// A closed box bounds the tapered shaft and the filter support. Its
// smoothly interpolated diagonal lets the fragment shader recover the
// centreline in eye-relative metres without any extra vertex attributes.
void riggingGlass(Builder &b) {
    constexpr double guard = .050; // Also in shaders/rigging.frag.
    constexpr double half = .5 * (Whip::upper.station - Whip::lower.station);
    Whip whip;
    V3 centre = whip.base + (Whip::lower.station + half) * whip.axis;
    float radii =
        float(std::round(1e4 * Whip::lower.radius) * 256. + std::round(1e4 * Whip::upper.radius));
    uint32_t start = b.vertices.size();
    for (int i = 0; i < 8; i++) {
        double along = i & 2 ? 1. : -1.;
        V3 diagonal = east * (i & 1 ? 1. : -1.) + whip.axis * along +
                      cross(east, whip.axis) * (i & 4 ? 1. : -1.);
        V3 p = centre + guard * diagonal + whip.axis * (along * half);
        b.vertices.push_back({pack(p, beacon),
                              pack(unit(diagonal), 1),
                              {float(whip.axis.y), float(half), 0, radii}});
    }
    constexpr uint32_t corners[]{1, 3, 7, 1, 7, 5, 0, 4, 6, 0, 6, 2, 2, 6, 7, 2, 7, 3,
                                 0, 1, 5, 0, 5, 4, 4, 5, 7, 4, 7, 6, 0, 2, 3, 0, 3, 1};
    static_assert(std::size(corners) == riggingIndices);
    for (auto i : corners) {
        b.indices.push_back(start + i);
    }
}
} // namespace fly::wyvern
