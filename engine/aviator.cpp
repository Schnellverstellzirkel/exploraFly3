#include "loft.hpp"

namespace fly::wyvern {
namespace {
// Kit numbers are also used by pilotMaterial(). Head fittings are laid
// out in millimetres from the midpoint of the eyes in the neutral pose.
enum Kit {
    suit,
    liner,
    web,
    rubber,
    mask,
    tape,
    vest,
    glove,
    boot,
    badge,
    hose,
    sleeves,
    slacks,
    gaunt,
    finger,
    thumbSkin,
    safety,
    gauze,
    bronze,
    vent,
    microphone,
    chin,
    lapel,
    placket
};

V3 head(double x, double y, double z) {
    return eye + V3{x, y, z} * .001;
}

double blend(double lo, double hi, double x) {
    double t = std::clamp((x - lo) / (hi - lo), 0., 1.);
    return t * t * (3 - 2 * t);
}

double bell(double x) {
    return std::exp(-x * x);
}

// AP 1182E, Vol 1 §1 Ch 5, Fig 8 (1955). The hard shell clears the
// receivers and nape strap of the separate F-type communications cap.
// Parametrize the edge by its azimuth, then loft to a smooth pole.
V3 shell(double u, double v) {
    static const Loft<9> edge({{{-1, {-30}},
                                {-.71, {-48}},
                                {-.22, {-69}},
                                {.18, {-74}},
                                {.37, {-63}},
                                {.47, {-9}},
                                {.59, {25}},
                                {.79, {35}},
                                {1, {37}}}});
    double a = 2 * pi * u;
    double c = std::cos(a), s = std::sin(a);
    double angle = std::acos((edge(c).x - 22.) / 123.) * (1. - v);
    double z = 22 + 123 * std::cos(angle);
    double r = std::sin(std::min(angle, .5 * pi)) * (1 - .045 * blend(20, -78, z));
    double y = -79 + r * c * (c < 0 ? 123 : 116);
    double ears = 17 * bell((y + 85) / 55) * blend(92, 54, z);
    return head((97 + ears) * r * s, y, z);
}

void dome(Builder &b) {
    b.detail = liner;
    b.ellipsoid(clothing, head(0, -77, -16), {.087, .097, .106}, 16, 10);
    b.patch(helmet, 52, 15, shell, true, true);
    b.detail = rubber;
    b.sweep(clothing, curve<52>([](double t) { return shell(t, 0); }), north, .004, .004, 6);
    for (double side : {-1., 1.}) {
        for (double f : {.024, .08, .14, .21, .29, .39, .472}) {
            V3 cap = shell(side * f, .064);
            b.ellipsoid(steel, cap, {.0037, .0037, .0037}, 7, 4);
        }
    }
}

// Doubly curved acrylic Mk 2 glare screen, dark hard edge and the
// adjustable centre rail of the Mk 1A shell.
V3 shield(double u, double v) {
    double t = 2 * u - 1;
    double a = t * (1.105 + .14 * v);
    double z =
        std::lerp(-43. + 25 * bell(t / .26) + 12 * blend(.75, 1., std::abs(t)), 48. - 6 * t * t, v);
    return head(111 * std::sin(a), -73 + (137. - .0038 * z * z) * std::cos(a), z);
}

void screen(Builder &b) {
    b.patch(visor, 28, 8, shield, true);
    b.detail = rubber;
    for (double v : {0., 1.}) {
        b.sweep(clothing, curve<28>([&](double u) { return shield(u, v); }), north, .0021, .0021,
                5);
    }
    for (double side : {0., 1.}) {
        b.sweep(clothing, curve<8>([&](double v) { return shield(side, v); }), north, .0021, .0021,
                5);
    }
    auto rail = [](double t) {
        auto p = shell(0., t * .74);
        return p + unit(p - head(0, -79, 22)) * .003;
    };
    b.sweep(clothing, curve<12>(rail), north, .011, .004, 8, true);
    b.sweep(steel, curve<12>(rail), north, .003, .0044, 6);
    b.ellipsoid(steel, rail(1), {.009, .008, .006}, 8, 5);
    b.box(dark, head(0, 48, 46), {.013, .014, .008});
    b.rod(steel, head(0, 50, 52), head(0, 69, 57), .004, .005, 8);
    b.ellipsoid(dark, head(0, 70, 57), {.010, .005, .010}, 10, 6);
}

// Fasteners, grille and microphone refer to one metric chart on the
// front of each fitting. A fan retains a sharp edge at the face.
struct Socket {
    V3 centre;
    Axes frame;

    Socket(V3 p, V3 outward) : centre(p) {
        frame.forward = unit(outward);
        frame.right = unit(cross(frame.forward, zenith), east);
        frame.up = cross(frame.right, frame.forward);
    }

    V3 at(double x, double y, double z) const { return centre + frame.world(V3{x, y, z} * .001); }

    void rim(Builder &b, Finish m, double from, double to, double base, double radius) const {
        b.rod(m, at(0, from, 0), at(0, to, 0), base * .001, radius * .001, 20);
    }

    void disk(Builder &b, Finish m, double radius) const {
        uint32_t first = b.vertices.size();
        auto emit = [&](double x, double y) {
            b.vertices.push_back({pack(at(x, 0, y), m),
                                  pack(frame.forward, 1),
                                  {float(x * .001), float(y * .001), b.part, b.detail}});
        };
        emit(0, 0);
        constexpr unsigned count = 20;
        for (unsigned i = 0; i < count; ++i) {
            double t = 2 * pi * i / count;
            emit(radius * std::sin(t), radius * std::cos(t));
            b.indices.insert(b.indices.end(), {first, first + i + 1, first + (i + 1) % count + 1});
        }
    }
};

// AP 1182E §4 Chapter 4 figs. 1–3. The left inspiratory valve has a
// gauze filter. The two expiratory valves vent below the microphone.
void valves(Builder &b) {
    Socket filter(head(-59, 43, -75), {-1, .59, -.15});
    b.detail = mask;
    filter.rim(b, clothing, -18, -4, 20, 15);
    filter.rim(b, clothing, -4, -2, 15, 14.8);
    b.detail = bronze;
    filter.rim(b, clothing, -2, 0, 14.8, 14.7);
    b.detail = gauze;
    filter.disk(b, clothing, 14.7);

    Socket exit(head(0, 82, -122), {0, .23, -1});
    b.detail = mask;
    // The outlet is a moulded trunk turning away from the face. The
    // rolled edge shares its last radius with the bore and guard.
    const Loft<6> tube({{{-44, {15, 52}},
                         {-32, {20, 66}},
                         {-19, {18, 77}},
                         {-6, {15, 81}},
                         {-3, {15.2, 81.7}},
                         {0, {16.6, 82}}}});
    b.patch(
        clothing, 20, 7,
        [&](double u, double v) {
            double y = tube.position(v), a = u * 2 * pi;
            auto d = tube(y);
            V3 p = head(0, d.y, -122 - y);
            return p + exit.frame.world(V3{std::sin(a), 0, std::cos(a)} * .001 * d.x);
        },
        false, true);
    b.detail = vent;
    exit.disk(b, clothing, 16.6);

    Socket mic(head(0, 86, -66), {0, 1, .092});
    b.detail = mask;
    mic.rim(b, clothing, -27, -6, 24, 19.8);
    b.detail = rubber;
    mic.rim(b, clothing, -6, -2, 19.8, 19.8);
    mic.rim(b, clothing, -2, 0, 19.8, 18.9);
    b.detail = microphone;
    mic.disk(b, clothing, 18.9);
    b.box(dark, mic.at(0, 1, 0), {.009, .002, .006}, mic.frame);
    b.box(dark, mic.at(0, 4, -1), {.012, .003, .003}, mic.frame);
    b.detail = bronze;
    b.ellipsoid(clothing, mic.at(-7, 7, -1), {.002, .0008, .0019}, 7, 4);
    for (double s : {-1., 1.}) {
        b.ellipsoid(steel, mic.at(8 * s, 0, 10 * s), {.0019, .0012, .0019}, 6, 4);
    }
}

// Type H. Roll the seal around the cheeks and taper the bridge over
// the nose. Each section gives half-width and front/back ordinates.
void breathingMask(Builder &b) {
    const Loft<8> profile({{{-127, {12, 59, 25}},
                            {-114, {27, 69, 2}},
                            {-99, {43, 74, -26}},
                            {-74, {57, 75, -41}},
                            {-49, {56, 68, -31}},
                            {-37, {46, 65, -16}},
                            {-18, {24, 56, 1}},
                            {-9, {8, 31, 9}}}});
    b.detail = mask;
    b.patch(
        clothing, 20, 14,
        [&](double u, double v) {
            double z = profile.position(v), angle = u * 2 * pi;
            auto d = profile(z);
            return head(d.x * std::sin(angle), std::lerp(d.z, d.y, .5 + .5 * std::cos(angle)), z);
        },
        true, true);
    valves(b);
    for (double side : {-1., 1.}) {
        // The narrow upper tape follows the individual face sections.
        // Generate the lower sling and cheek strap in the same chart.
        b.detail = chin;
        auto wrap = [&](double angle, double z, double lift) {
            auto d = profile(z);
            return head(side * (d.x + lift) * std::sin(angle),
                        .5 * (d.y + d.z) + (.5 * (d.y - d.z) + lift) * std::cos(angle), z);
        };
        size_t first = b.vertices.size();
        b.patch(
            clothing, 2, 9,
            [&](double u, double v) {
                double angle = 1.70 * v;
                return wrap(angle, -31 - 27 * v * v + (u - .5) * 19, 1.52);
            },
            side < 0);
        for (size_t i = first; i < b.vertices.size(); ++i) {
            auto &v = b.vertices[i];
            v.param.x = (v.param.x - .5f) * .019f;
            v.param.y *= .094f;
        }
        auto strap = [&](auto path, V3 ref) {
            size_t start = b.vertices.size();
            b.sweep(clothing, path, ref, .0098, .0022, 6, true);
            for (size_t i = start; i < b.vertices.size(); ++i) {
                auto &v = b.vertices[i];
                v.param.x = .010f * std::sin(2 * pi * v.param.x);
            }
        };
        std::array sling{head(0, 21, -122),        head(20 * side, 17, -116),
                         head(39 * side, 9, -104), head(53 * side, 7, -90),
                         head(59 * side, 4, -72),  head(61 * side, 5, -58)};
        strap(sling, -zenith);
        std::array cheek{head(59 * side, 8, -61), head(66 * side, -6, -64),
                         head(76 * side, -32, -53), head(84 * side, -55, -43)};
        strap(cheek, V3{side, 0, 0});
        // The fitting lies across the short elastic strap, with an open
        // centre so that the webbing remains visible under the rollers.
        V3 along = unit(cheek[2] - cheek[0]), across = unit(cross(along, east));
        Axes fit{across, cross(along, across), along};
        V3 p = cheek[1] + east * (side * .0025);
        for (double s : {-1., 1.}) {
            b.rod(steel, p + fit.world({s * .011, 0, -.008}), p + fit.world({s * .011, 0, .008}),
                  .0016, .0016, 5);
            b.rod(steel, p + fit.world({-.012, 0, s * .007}), p + fit.world({.012, 0, s * .007}),
                  .002, .002, 6);
        }
        b.detail = mask;
        b.rod(clothing, wrap(1.05, -31, 2), wrap(1.05, -54, 2), .0025, .0025, 6);
        b.ellipsoid(steel, cheek.back(), {.003, .006, .006}, 8, 5);
    }
    b.detail = rubber;
    b.rod(clothing, head(0, 42, -106), head(0, 66, -132), .020, .016, 12);
    b.rod(steel, head(0, 63, -128), head(0, 68, -135), .0165, .0165, 12);
}

// Seated pilot. Dimensions in metres, measured up from the airframe datum.
// Section half-width, sternum ordinate and rear face. Shoulder breadth
// includes both upper sleeves, built separately for joint articulation.
const Loft<13> trunk({{{.731, {.119, -.112, -.304}},
                       {.770, {.170, -.058, -.330}},
                       {.854, {.182, -.034, -.354}},
                       {.947, {.157, -.052, -.370}},
                       {1.048, {.165, -.062, -.391}},
                       {1.146, {.181, -.078, -.404}},
                       {1.224, {.196, -.100, -.411}},
                       {1.283, {.195, -.128, -.414}},
                       {1.320, {.185, -.153, -.399}},
                       {1.351, {.129, -.165, -.363}},
                       {1.372, {.079, -.181, -.332}},
                       {1.421, {.067, -.177, -.304}},
                       {1.454, {.063, -.180, -.297}}}});

V3 torso(double u, double v) {
    double z = trunk.position(v);
    V3 d = trunk(z);
    double a = 2 * pi * u, s = std::sin(a), c = std::cos(a);
    // Cloth bunches below the ribs and under the arm. Keep broad folds
    // in the silhouette. Narrow stitching belongs to the material chart.
    double compression = .006 * bell((z - .977) / .088) + .003 * bell((z - 1.242) / .091);
    double folds =
        compression * (std::sin(63 * z + 2 * s) + .31 * std::sin(87 * z - 2 * c + 3 * s));
    double r = 1 + .22 * s * s * c * c;
    return {s * (r * d.x + folds), .5 * (d.y + d.z) + c * (.5 * r * (d.y - d.z) + folds), z};
}

void coverall(Builder &b) {
    b.detail = suit;
    size_t first = b.vertices.size();
    b.patch(clothing, 24, 30, torso, true, true);
    for (size_t i = first; i < b.vertices.size(); ++i) {
        b.vertices[i].param.y = b.vertices[i].point.z;
    }
    b.detail = liner;
    // A close scarf closes the neck inside the collar, including when
    // the camera looks back over the shoulders from the pilot position.
    V3 neck{0., -.239, 1.454};
    b.patch(
        clothing, 24, 2,
        [&](double u, double v) {
            return neck + (torso(u, 1) - neck) * v + zenith * (.004 * (1 - v * v));
        },
        false, true);
    // AP 1182E §1 Ch. 3, 1951 lightweight pattern. The covered
    // button placket follows the sternum. Its edge turns back towards
    // the suit. Use the same longitudinal stations as the coverall.
    b.detail = placket;
    first = b.vertices.size();
    b.patch(
        clothing, 5, 12,
        [](double u, double v) {
            double t = (7. + 12 * v) / 30.;
            double x = .036 * u - .010;
            double a = std::asin(x / trunk(trunk.position(t)).x);
            double fold = .001 + .0026 * std::sin(pi * u);
            return torso(a / (2 * pi), t) + north * fold;
        },
        true);
    for (size_t i = first; i < b.vertices.size(); ++i) {
        auto &v = b.vertices[i];
        v.param.x = (v.param.x - .5f) * .036f;
        v.param.y = v.point.z;
    }
    // A folded stand-and-fall collar runs from the nape into two
    // short lapels. The darker scarf underneath closes the neckline.
    const Loft<6> inner({{{0., {0, -.330, 1.395}},
                          {.24, {.064, -.292, 1.395}},
                          {.51, {.063, -.195, 1.377}},
                          {.76, {.033, -.157, 1.346}},
                          {.9, {.020, -.134, 1.317}},
                          {1., {.004, -.110, 1.274}}}});
    const Loft<6> edge({{{0., {0, -.372, 1.356}},
                         {.24, {.118, -.293, 1.357}},
                         {.51, {.114, -.185, 1.336}},
                         {.76, {.097, -.146, 1.314}},
                         {.9, {.088, -.131, 1.294}},
                         {1., {.068, -.114, 1.266}}}});
    for (double side : {-1., 1.}) {
        auto at = [&](double u, double v) {
            auto a = inner(v), c = edge(v);
            V3 along = unit(inner(v + .01) - inner(v - .01));
            V3 n = unit(cross(c - a, along));
            return hadamard(a + (c - a) * u + n * (.006 * std::sin(pi * u)), {side, 1, 1});
        };
        b.detail = lapel;
        first = b.vertices.size();
        b.patch(clothing, 4, 12, at, side < 0);
        for (size_t i = first; i < b.vertices.size(); ++i) {
            auto &v = b.vertices[i];
            v.param.x = (v.param.x - .5f) * .060f;
            v.param.y *= .325f;
        }
        b.detail = liner;
        b.sweep(clothing, curve<12>([&](double v) { return at(1, v); }), zenith, .0014, .0014, 5);
        b.sweep(clothing, curve<4>([&](double u) { return at(u, 1); }), zenith, .0014, .0014, 5);
    }
}

// The folded stole wraps around the neck. Use the same centreline for
// the webbing over the shoulders, with a separate lower belt run.
const Loft<13> stole({{{0., {.076, -.038, 1.005}},
                       {.07, {.083, -.052, 1.076}},
                       {.16, {.093, -.074, 1.161}},
                       {.25, {.110, -.113, 1.244}},
                       {.32, {.118, -.140, 1.297}},
                       {.37, {.120, -.163, 1.328}},
                       {.44, {.124, -.221, 1.356}},
                       {.52, {.121, -.292, 1.366}},
                       {.57, {.117, -.334, 1.362}},
                       {.63, {.104, -.380, 1.342}},
                       {.74, {.100, -.401, 1.232}},
                       {.87, {.091, -.370, 1.124}},
                       {1., {.088, -.352, 1.023}}}});

V3 preserver(double side, double t) {
    return hadamard(stole(t), {side, 1, 1});
}

// The folded stole and straps share a local frame. Taking their offsets
// in this frame prevents twist at the shoulders from burying the webbing.
struct Shoulder {
    V3 centre, across, normal;

    Shoulder(double side, double t) {
        centre = preserver(side, t);
        V3 tangent = unit(preserver(side, t + .008) - preserver(side, t - .008));
        normal = unit(cross(tangent, east));
        across = cross(tangent, normal);
    }

    V3 section(double u, double width, double thickness) const {
        double x = std::sin(2 * pi * u), y = std::cos(2 * pi * u);
        double r = 1. / std::sqrt(std::sqrt(x * x * x * x + y * y * y * y));
        return centre + (across * (x * width) + normal * (y * thickness)) * r;
    }
};

Shoulder webbing(double side, bool outer, double t) {
    Shoulder frame(side, std::max(0., t));
    double pocket = .018 * bell((t - .092) / .069);
    frame.centre += frame.normal * (.026 + pocket) + frame.across * (side * (outer ? -.026 : .024));
    V3 anchor{side * (outer ? .145 : .108), -.439, 1.328};
    anchor += V3{0, -.46, -.38} * (t - .694);
    frame.centre += (anchor - frame.centre) * blend(.62, .694, t);
    V3 clasp{side * (outer ? .052 : .018), outer ? -.028 : -.009, outer ? .949 : .976};
    frame.centre += (clasp - frame.centre) * blend(.026, -.074, t);
    return frame;
}

void flotation(Builder &b) {
    b.detail = vest;
    auto nape = [](double t) {
        double a = pi * (t - .5);
        return V3{.111 * std::sin(a), -.265 - .102 * std::cos(a), 1.376 + .026 * std::cos(a)};
    };
    b.sweep(clothing, curve<16>(nape), zenith, .026, .031, 10, true);
    for (double side : {-1., 1.}) {
        auto body = [&](double t) { return preserver(side, t); };
        b.detail = vest;
        b.patch(
            clothing, 12, 28,
            [&](double u, double t) { return Shoulder(side, t).section(u, .065, .022); }, false,
            true);
        b.detail = badge;
        b.sweep(clothing, curve<16>([&](double t) { return body(.52 * t) - east * (side * .063); }),
                north, .0027, .010, 6, true);
        b.detail = vest;
        // Folded pockets are attached to the front of the stole.
        V3 p = body(.076) + V3{0, .023, 0};
        Axes axes = orientation(0., rad(13));
        b.box(clothing, p, {.053, .008, .047}, axes);
        b.detail = tape;
        b.box(clothing, p + axes.world({0, .007, .034}), {.055, .005, .012}, axes);
        b.ellipsoid(steel, p + axes.world({0, .012, .030}), {.005, .003, .005}, 8, 4);
    }
}

void harness(Builder &b) {
    // The light parachute straps are distinct from the darker ZF
    // shoulder straps. They share the convex run over the stole.
    for (double side : {-1., 1.}) {
        for (bool outer : {true, false}) {
            b.detail = outer ? web : safety;
            size_t first = b.vertices.size();
            b.patch(
                clothing, 8, 25,
                [&](double u, double v) {
                    auto frame = webbing(side, outer, std::lerp(-.074, .694, v));
                    return frame.section(u, outer ? .022 : .025, .004);
                },
                false, true);
            for (size_t i = first; i < b.vertices.size(); ++i) {
                auto &v = b.vertices[i];
                auto a = 2 * pi * v.param.x;
                double x = std::sin(a), z = std::cos(a);
                v.param.x = float(x * (outer ? .022 : .025) /
                                  std::sqrt(std::sqrt(x * x * x * x + z * z * z * z)));
                v.param.y *= .768f;
            }
        }
        b.detail = liner;
        auto path = [&](double t) { return webbing(side, false, t).centre; };
        // Twin-bar adjuster and doubled-over tail of the strap.
        V3 p = path(.239);
        V3 along = unit(path(.251) - path(.227)), across = unit(cross(north, along));
        Axes fit{across, cross(along, across), along};
        for (double sign : {-1., 1.}) {
            b.box(steel, p + fit.world({sign * .028, 0., 0.}), {.003, .006, .020}, fit);
            b.box(steel, p + fit.world({0., 0., sign * .018}), {.026, .006, .0028}, fit);
        }
        b.box(steel, p + fit.forward * .004, {.026, .004, .002}, fit);
        b.box(clothing, p + fit.world({0, .006, -.047}), {.021, .003, .026}, fit);
        std::array lap{V3{.193 * side, -.225, .818}, V3{.189 * side, -.175, .853},
                       V3{.160 * side, -.078, .899}, V3{.109 * side, -.039, .935},
                       V3{.056 * side, -.014, .947}, V3{.019 * side, -.012, .956}};
        b.sweep(clothing, lap, unit(V3{side, .15, 0}), .026, .004, 8, true);
    }
    V3 centre{0, -.013, .959};
    b.rod(steel, centre - north * .011, centre + north * .010, .035, .034, 20);
    b.ellipsoid(dark, centre + north * .011, {.033, .007, .033}, 16, 7);
    b.ellipsoid(steel, centre + north * .018, {.022, .005, .022}, 14, 6);
    b.box(dark, centre + north * .023, {.012, .003, .003}, orientation(0., 0., -.45));
}

void connections(Builder &b) {
    // The mask line loops forward to allow head travel, passes the
    // starboard thigh clip and terminates on the cockpit regulator line.
    const Loft<14> breathing({{{0., head(0, 66, -132)},
                               {.024, {.001, -.088, 1.365}},
                               {.085, {-.004, -.055, 1.311}},
                               {.171, {-.022, -.043, 1.228}},
                               {.253, {-.056, -.016, 1.152}},
                               {.326, {-.093, .011, 1.097}},
                               {.386, {-.105, .021, 1.041}},
                               {.435, {-.095, .029, 1.000}},
                               {.485, {-.056, .036, .968}},
                               {.537, {-.009, .035, .954}},
                               {.600, {.053, .027, .946}},
                               {.704, {.148, -.006, .937}},
                               {.756, {.194, -.040, .929}},
                               {.810, {.228, -.086, .930}}}});
    // Encode deformation by distance along the hose. Its terminal
    // ring stays fixed on the seat, even if it is above the shoulder.
    auto bind = [&](size_t first, double fixed) {
        for (auto i = first; i < b.vertices.size(); ++i) {
            auto &vertex = b.vertices[i];
            vertex.param.z = float(6 + .25 * blend(.01, fixed, vertex.param.y));
        }
    };
    b.detail = hose;
    auto tube = [&](double t) { return breathing(.810 * t); };
    size_t start = b.vertices.size();
    b.sweep(clothing, curve<46>(tube), east, .013, .013, 10);
    b.detail = rubber;
    bind(start, .341);
    b.part = 0;
    b.rod(steel, tube(.855), tube(.89), .017, .016, 12);
    b.rod(clothing, tube(.96), tube(1.), .019, .016, 12);
    b.box(steel, tube(.97), {.019, .009, .019}, orientation(-.55));
    b.part = 6;
    // The microphone lead loops under the left cheek. A separate
    // intercom cable leaves the liner and crosses the port shoulder.
    const Loft<7> mic({{{0., head(-12, 72, -75)},
                        {.030, head(-27, 78, -97)},
                        {.074, head(-52, 64, -124)},
                        {.127, head(-72, 17, -135)},
                        {.179, head(-82, -32, -119)},
                        {.221, head(-84, -70, -94)},
                        {.255, head(-82, -80, -64)}}});
    b.sweep(clothing, curve<16>([&](double t) { return mic(.255 * t); }), east, .0036, .0036, 6);
    b.rod(clothing, head(-11, 67, -69), head(-27, 78, -97), .007, .0044, 7);
    std::array cable{head(-86, -85, -65),     head(-90, -91, -93),     head(-97, -102, -122),
                     V3{-.112, -.304, 1.381}, V3{-.120, -.381, 1.375}, V3{-.139, -.421, 1.338}};
    start = b.vertices.size();
    b.sweep(clothing, cable, east, .0051, .0051, 7);
    bind(start, b.vertices.back().param.y - .018);
}

// The same bind pose is used in aviator_motion.glsl. Body lengths,
// gripping poses and pedal alignment are checked in tests/pilot-motion.cpp.
struct Limb {
    V3 root, joint, end;
    int index;
};

constexpr Limb column{
    {.183, -.241, 1.311}, {.21410345, -.13649142, .99953973}, {.041, .076, 1.088}, 7};
constexpr Limb throttle{
    {-.183, -.241, 1.311}, {-.23934, -.29340, .99009}, {-.287, -.010, 1.009}, 8};

// A single swept surface crosses the elbow. Rounding the bone corner
// keeps the inner sleeve from turning inside out on a tight grasp.
void sleeve(Builder &b, const Limb &arm) {
    V3 upper = unit(arm.joint - arm.root), lower = unit(arm.end - arm.joint);
    V3 axis = unit(cross(upper, lower));
    double a = fly::length(arm.joint - arm.root), c = fly::length(arm.end - arm.joint);
    const Loft<10> profile({{{-a - .058, {.009}},
                             {-a - .023, {.064}},
                             {-a + .026, {.075}},
                             {-a + .126, {.066}},
                             {-.083, {.058}},
                             {-.018, {.060}},
                             {.069, {.060}},
                             {.143, {.055}},
                             {c - .096, {.046}},
                             {c - .069, {.032}}}});
    auto range = [&](double v) { return profile.position(v); };
    b.detail = sleeves;
    uint32_t first = b.vertices.size();
    b.patch(
        clothing, 16, 36,
        [&](double u, double v) {
            double x = range(v), angle = u * 2 * pi;
            double h = .145;
            double t = std::clamp(.5 + .5 * x / h, 0., 1.);
            double y = h * t * t + std::max(0., x - h);
            V3 centre = arm.joint + upper * (x - y) + lower * y;
            V3 tangent = unit(upper * (1 - t) + lower * t);
            double inner = std::cos(angle), outer = std::sin(angle);
            V3 radial = axis * outer + cross(axis, tangent) * inner;
            double fold = std::sin(72 * x + 2.45 * outer) + .30 * std::sin(109 * x - 2.5 * inner);
            double gather = .003 * bell((x + .145) / .132) + .005 * bell((x - .125) / .131);
            double radius = profile(x).x + fold * gather;
            radius += .009 * bell(x / .082) * (.5 - inner);
            return centre + radial * radius;
        },
        false, true);
    for (auto i = first; i < b.vertices.size(); ++i) {
        auto &v = b.vertices[i];
        double d = range(v.param.y);
        v.param.y = float(d);
        double weight = blend(-.119, .119, d) + blend(c - .083, c - .015, d);
        v.param.z = float(arm.index + .25 * weight);
    }
}

// Grasp coordinates in millimetres. Positive Y goes from heel to
// knuckles. The left power lever is grasped palm down, the right
// control column with the back of the hand to starboard.
struct Grasp {
    bool left;

    V3 hand(double x, double y, double z) const {
        if (left) {
            return V3{-.292, .056, 1.002} + V3{z, y, x} * .001;
        }
        return V3{0, .145, 1.097} + V3{x - .15 * z, y + 2 * blend(0, 40, z), z} * .001;
    }
};

void fingers(Builder &b, Grasp fit) {
    // Digit centres from index to little finger. The last two reach
    // less far around the handle. Clearance for the column lever follows
    // its forward surface between the first and second knuckles.
    b.detail = finger;
    constexpr double offsets[]{27, 6, -15, -34};
    constexpr double breadth[]{10.7, 11.1, 10.4, 9.3};
    constexpr double reach[]{3.13, 3.37, 3.13, 2.77};
    for (int i = 0; i < 4; ++i) {
        b.patch(
            clothing, 10, 16,
            [&](double u, double v) {
                double q = 2 * pi * u;
                double f = blend(.875, 1., v);
                double a = std::lerp(-.36, reach[i], v) + .073 * f;
                double ca = std::cos(a), sa = std::sin(a);
                double transverse = std::sin(q), outward = std::cos(q);
                double ridge = bell((v - .369) / .081) + .72 * bell((v - .643) / .064);
                double radius = breadth[i] * (1. - .126 * v + .065 * ridge) *
                                std::cos(.5 * pi * std::max(0., 8 * v - 7));
                double r = (fit.left ? 23.5 : 19.8) + breadth[i] - .7 + 1.35 * ridge;
                r += (fit.left ? .5 : 4.7) * bell((a - 1.651) / .50) + outward * radius;
                r += 4. * bell(v / .22);
                double z =
                    offsets[i] * (1. - .09 * v) + radius * transverse - 1.7 * std::sin(pi * v);
                return fit.hand(r * ca, r * sa, z);
            },
            !fit.left, true);
    }
    // Opposing thumb from a buried thenar pad to a domed tip.
    const Loft<8> thumb({{{0., {24, -42, 6}},
                          {.174, {18, -38, 15}},
                          {.324, {6, -34, 24}},
                          {.485, {-10, -32, 31}},
                          {.614, {-24, -29, 32}},
                          {.744, {-36, -21, 28}},
                          {.86, {-41, -11, 23}},
                          {1., {-44, 3, 18}}}});
    auto bent = [&](double t) {
        V3 p = thumb(t);
        return fit.hand(p.x, p.y - (fit.left ? 3. : 0.) * bell((t - .48) / .25), p.z);
    };
    b.detail = thumbSkin;
    b.patch(
        clothing, 12, 16,
        [&](double u, double v) {
            V3 axis = unit(bent(v + .015) - bent(v - .015));
            V3 r = unit(cross(axis, fit.left ? east : zenith));
            V3 up = cross(r, axis);
            double a = 2 * pi * u;
            double radius = .012 + .005 * bell((v - .12) / .218) + .0009 * bell((v - .645) / .074);
            radius *= (.64 + .36 * blend(0, .153, v)) * std::cos(.5 * pi * std::max(0., 8 * v - 7));
            return bent(v) + (r * std::sin(a) + up * (1.025 * std::cos(a))) * radius;
        },
        false, true);
}

void gauntlet(Builder &b, const Limb &arm) {
    Grasp fit{arm.index == 8};
    double base = fit.left ? 8. : 39.;
    double lift = fit.left ? 3. : 0.;
    const Loft<12> shape({{{-163, {base, 54, 56}},
                           {-155, {base, 54, 55}},
                           {-125, {base, 48, 50}},
                           {-99, {base, 39, 44}},
                           {-76, {base, 31, 39}},
                           {-60, {base * .79 + 5, 26, 39}},
                           {-47, {base * .5 + 13, 23, 41}},
                           {-35, {26 + lift, 22, 44}},
                           {-22, {31 + lift, 18, 45}},
                           {-10, {35 + lift, 15, 45}},
                           {1, {34 + lift, 13, 42}},
                           {10, {30 + lift, 8, 36}}}});
    V3 f = unit(arm.end - arm.joint), span = fit.left ? east : zenith;
    V3 side = unit(span - f * dot(f, span)), normal = cross(f, side) * (fit.left ? -1. : 1.);
    uint32_t first = b.vertices.size();
    b.detail = gaunt;
    b.patch(
        clothing, 20, 33,
        [&](double u, double v) {
            double y = shape.position(v), a = 2 * pi * u;
            V3 d = shape(y);
            double z = std::sin(a), outer = std::cos(a);
            double gather = bell((y + 64) / 20);
            double crease = 2.6 * gather * std::sin(4 * a + y * .16) +
                            1.3 * bell((y + 6) / 22) * std::sin(a * 4);
            crease += 2.1 * bell((y + 125) / 43) * std::sin(3 * a + y * .062);
            double sideWidth = z * (d.z + crease);
            double height = outer * (d.y + crease);
            V3 cuff = arm.end + (f * (y + 68) + side * sideWidth + normal * height) * .001;
            V3 palm = fit.hand(d.x + height - 5 * z * z, y, -4 + sideWidth);
            return cuff + (palm - cuff) * blend(-104, -45, y);
        },
        !fit.left, true);
    for (auto i = first; i < b.vertices.size(); ++i) {
        auto &v = b.vertices[i];
        double y = shape.position(v.param.y);
        v.param.y = float(.001 * y);
        v.param.z = float(arm.index + .25 + .25 * blend(-140, -50, y));
    }
    b.part = arm.index + .5f;
    fingers(b, fit);
}

Limb leg(double side) {
    return {{side * .091, -.222, .826},
            {side * .14717317, .23284751, .86590381},
            {side * .130, .430, .424},
            9};
}

// Trousers are compressed at the seat, fuller across the front of the
// kneecap and gathered under the tall boot shaft.
void trousers(Builder &b, const Limb &legPose) {
    V3 upper = unit(legPose.joint - legPose.root), lower = unit(legPose.end - legPose.joint);
    V3 axis = unit(cross(upper, lower));
    double a = fly::length(legPose.joint - legPose.root);
    const Loft<11> profile({{{-a - .054, {.027, .049}},
                             {-a, {.078, .087}},
                             {-a + .072, {.085, .095}},
                             {-.281, {.072, .097}},
                             {-.183, {.065, .090}},
                             {-.084, {.063, .087}},
                             {.004, {.062, .089}},
                             {.082, {.063, .072}},
                             {.171, {.069, .068}},
                             {.240, {.059, .060}},
                             {.298, {.041, .042}}}});
    b.detail = slacks;
    uint32_t first = b.vertices.size();
    b.patch(
        clothing, 16, 40,
        [&](double u, double v) {
            double x = profile.position(v), angle = u * 2 * pi;
            double h = .136, t = std::clamp(.5 + .5 * x / h, 0., 1.);
            double y = h * t * t + std::max(0., x - h);
            V3 centre = legPose.joint + upper * (x - y) + lower * y;
            V3 tangent = unit(upper * (1 - t) + lower * t);
            double inner = std::cos(angle), outer = std::sin(angle);
            // The mass on the outside of the thigh extends towards the
            // knee. On the inside it tapers away from the stick hinge.
            centre.x += std::copysign(.017 * bell((x + .170) / .146) + .004 * bell(x / .096),
                                      legPose.root.x);
            V3 d = profile(x);
            double folds =
                .0049 * std::sin(59 * x + 2.7 * outer) + .0013 * std::sin(87 * x + 3.2 * inner);
            double wrinkle =
                folds * (.22 + .78 * bell((x + .087) / .081) + bell((x - .205) / .118));
            double knee = .017 * bell(x / .075) * (.28 - inner);
            V3 cloth = centre + axis * (outer * (d.x + wrinkle)) +
                       cross(axis, tangent) * (inner * (d.y + wrinkle + knee));
            // The pan bolster presses into the outside of each thigh.
            // Compression eases continuously as the legs clear the lip.
            double out = std::abs(cloth.x);
            if (out > .190 && cloth.y < .135) {
                double seated = .190 + .012 * std::tanh((out - .190) / .012);
                cloth.x =
                    std::copysign(std::lerp(seated, out, blend(.080, .135, cloth.y)), cloth.x);
            }
            return cloth;
        },
        false, true);
    for (auto i = first; i < b.vertices.size(); ++i) {
        auto &v = b.vertices[i];
        double d = profile.position(v.param.y);
        v.param.y = float(d);
        v.param.z = float(9. + .25 * blend(-.119, .119, d));
    }
}

// AP 4380, §5 item 38. The sole shares its frame with the pedal face.
// Both heel and forefoot can meet the hardware without sinking into it.
void flyingBoot(Builder &b, double side) {
    auto limb = leg(side);
    V3 sole{.130 * side, .552, .461};
    auto axes = orientation(0., -.34);
    auto foot = [&](double x, double y, double z) {
        return sole + axes.world(V3{x, -z, y} * .001);
    };
    // Width, sole lift and instep height in millimetres.
    const Loft<11> profile({{{-151, {2, 0, 20}},
                             {-144, {31, 0, 61}},
                             {-108, {42, 0, 96}},
                             {-75, {43, 3, 121}},
                             {-42, {42, 7, 125}},
                             {-14, {48, 0, 93}},
                             {27, {52, 0, 71}},
                             {67, {52, 1, 63}},
                             {99, {46, 4, 55}},
                             {123, {28, 9, 38}},
                             {130, {2, 13, 27}}}});
    b.part = 9.5f;
    for (bool tread : {true, false}) {
        b.detail = tread ? rubber : boot;
        b.patch(
            clothing, 14, 20,
            [&](double u, double v) {
                double y = profile.position(v);
                V3 d = profile(y);
                double a = 2 * pi * u, s = std::sin(a), c = std::cos(a);
                double r = 1. / std::sqrt(std::sqrt(s * s * s * s + c * c * c * c));
                double z =
                    std::lerp(d.y + (tread ? 0 : 10), tread ? d.y + 15 : d.z, .5 + .5 * c * r);
                return foot(s * r * d.x * (tread ? 1. : .96), y, z);
            },
            false, true);
    }
    V3 toward = unit(limb.joint - limb.end);
    V3 right = unit(east - toward * dot(east, toward));
    V3 instep = cross(toward, right);
    const Loft<8> shaft({{{-.042, {.038, .047}},
                          {-.016, {.048, .053}},
                          {.028, {.049, .054}},
                          {.057, {.044, .050}},
                          {.121, {.052, .058}},
                          {.205, {.065, .070}},
                          {.214, {.068, .073}},
                          {.220, {.061, .067}}}});
    uint32_t first = b.vertices.size();
    b.patch(
        clothing, 14, 14,
        [&](double u, double v) {
            double x = shaft.position(v), a = 2 * pi * u;
            V3 d = shaft(x);
            double fold = .004 * bell((x - .052) / .045) * std::sin(147 * x + 2 * std::cos(a));
            return limb.end + toward * x + right * (std::sin(a) * (d.x + fold)) +
                   instep * (std::cos(a) * (d.y + fold));
        },
        true, true);
    for (auto i = first; i < b.vertices.size(); ++i) {
        auto &v = b.vertices[i];
        v.param.z = float(9.5 - .25 * blend(.002, .124, shaft.position(v.param.y)));
    }
    b.detail = liner;
    // The tongue is flanked by crossings of the laces.
    for (int k = 0; k < 5; ++k) {
        double y = 21 - 12 * k;
        for (double direction : {-1., 1.}) {
            b.sweep(clothing, curve<4>([&](double t) {
                        double at = y - 11 * t;
                        return foot(direction * (2 * t - 1) * 23, at,
                                    profile(at).z + 2 - 4 * std::abs(2 * t - 1));
                    }),
                    east, .0019, .0019, 5);
        }
    }
}

} // namespace

void Builder::aviator() {
    part = 6;
    occlusion = 1;
    dome(*this);
    screen(*this);
    breathingMask(*this);
    connections(*this);
    part = 0;
    detail = 0;
    occlusion = 1;
}

void Builder::crew() {
    occlusion = 1;
    coverall(*this);
    flotation(*this);
    harness(*this);
    occlusion = 1;
    sleeve(*this, column);
    sleeve(*this, throttle);
    gauntlet(*this, column);
    gauntlet(*this, throttle);
    for (double side : {-1., 1.}) {
        trousers(*this, leg(side));
        flyingBoot(*this, side);
    }
    part = 0;
    detail = 0;
    occlusion = 1;
}
} // namespace fly::wyvern
