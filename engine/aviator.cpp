#include "loft.hpp"
#include "aviator.hpp"
#include "portrait.hpp"
#include "spectacles.hpp"
#include <algorithm>
#include <cmath>

namespace fly::wyvern {
// Cotton gabardine. One cell contains a lengthwise end and one pick.
// Warp and weft crest in opposite phases on a two-over, two-under repeat.
// Work in micrometres so a central difference has physical slope.
Twill::Twill() : atlas(4 * (width * width * 4 - 1) / 3) {
    constexpr float sx = 25400.f / 120, sy = 25400.f / 66;
    constexpr int n = 8, yarns = width / n;
    constexpr float circle = 6.283185307f;
    static_assert(yarns % 4 == 0 && (1 << (levels - 1)) == width);
    std::vector<float> height(width * width);
    uint32_t seed = 0x31c77dab;
    auto noise = [&] {
        seed = 1664525u * seed + 1013904223u;
        return float(seed >> 8u) * (1.f / 8388608.f) - 1.f;
    };
    float spin[2][yarns], shade[2][yarns];
    for (int k = 0; k < 2; ++k) {
        for (int i = 0; i < yarns; ++i) {
            spin[k][i] = circle * noise();
            shade[k][i] = .048f * noise();
        }
    }
    auto unorm = [](float t) { return uint8_t(std::clamp(int(128.5f + 127.f * t), 0, 255)); };

    // Factor the two helical phases. Samples across a strand share
    // both the wander and the longitudinal twist of its centreline.
    struct Spin {
        float wander, s, c;
    };

    Spin warpTurn[width][yarns], weftTurn[yarns][width];
    float transverse[n], sine[n], cosine[n], crest[4 * n];
    for (int k = 0; k < n; ++k) {
        transverse[k] = (2 * k + 1.f) / n - 1;
        sine[k] = std::sin(circle * transverse[k]);
        cosine[k] = std::cos(circle * transverse[k]);
    }
    for (int k = 0; k < 4 * n; ++k) {
        crest[k] = 32 * std::cos(.25f * circle * (k + .5f) / n);
    }
    for (int strand = 0; strand < yarns; ++strand) {
        for (int sample = 0; sample < width; ++sample) {
            float t = (sample + .5f) / n;
            auto turn = [&](int k, float twist) {
                float u = .064f * std::sin(spin[k][strand] + t * (circle / 8));
                float a = spin[k][strand] + circle * (t * twist + u);
                return Spin{u, std::sin(a), std::cos(a)};
            };
            warpTurn[sample][strand] = turn(0, 21.f / yarns);
            weftTurn[strand][sample] = turn(1, 13.f / yarns);
        }
    }
    for (int j = 0; j < width; ++j) {
        int b = j / n;
        for (int i = 0; i < width; ++i) {
            int a = i / n;
            const auto &h = warpTurn[j][a], &r = weftTurn[b][i];
            float u = transverse[i % n] + h.wander, v = transverse[j % n] + r.wander;
            float p = h.s * cosine[i % n] + h.c * sine[i % n];
            float q = r.s * cosine[j % n] + r.c * sine[j % n];
            float warp = crest[(j - a * n) & (4 * n - 1)] + 48 * (1 - u * u) + 2.4f * p;
            float weft = -crest[(i - (b + 1) * n) & (4 * n - 1)] + 31 * (1 - v * v) + 3.6f * q;
            float fuzz = noise();
            int k = j * width + i;
            height[k] = std::max(warp, weft) + 1.8f * fuzz;
            float dye =
                warp > weft ? .096f + shade[0][a] + .103f * p : -.136f + shade[1][b] + .123f * q;
            atlas[4 * k + 2] = unorm(dye + .0078f * (height[k] - 45.f) + .158f * fuzz);
        }
    }
    auto at = [&](int i, int j) { return height[(j & (width - 1)) * width + (i & (width - 1))]; };
    for (int j = 0; j < width; ++j) {
        for (int i = 0; i < width; ++i) {
            float gx = (at(i + 1, j) - at(i - 1, j)) * (.5f * n / sx);
            float gy = (at(i, j + 1) - at(i, j - 1)) * (.5f * n / sy);
            int k = (j * width + i) * 4;
            atlas[k] = unorm(gx);
            atlas[k + 1] = unorm(gy);
            atlas[k + 3] = unorm(2 * (gx * gx + gy * gy) - 1);
        }
    }
    // Linear box filtering preserves both components of the mean
    // slope, colour and mean squared slope. Round ties to even.
    uint8_t *level = atlas.data();
    for (int size = width; size > 1; size /= 2) {
        uint8_t *to = level + size * size * 4, *out = to;
        for (int j = 0; j < size; j += 2) {
            for (int i = 0; i < size; i += 2) {
                for (int k = 0; k < 4; ++k) {
                    const uint8_t *from = level + (j * size + i) * 4 + k;
                    int sum = from[0] + from[4] + from[size * 4] + from[size * 4 + 4];
                    *out++ = uint8_t((sum + 1 + ((sum >> 2) & 1)) >> 2);
                }
            }
        }
        level = to;
    }
}

namespace {
// Kit numbers are also used by pilotMaterial().
enum Kit {
    suit,
    liner,
    web,
    rubber,
    tape = 5,
    vest,
    glove,
    boot,
    badge,
    sleeves = 11,
    slacks,
    gaunt,
    finger,
    thumbSkin,
    safety,
    lapel = 22,
    placket,
    gloveBag,
    pencils,
    turned,
    slide,
    doubler,
    tailWeb,
    keeper
};

double blend(double lo, double hi, double x) {
    double t = std::clamp((x - lo) / (hi - lo), 0., 1.);
    return t * t * (3 - 2 * t);
}

double bell(double x) {
    return std::exp(-x * x);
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
                       {1.387, {.073, -.175, -.322}},
                       {1.406, {.072, -.178, -.319}}}});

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
    V3 neck{0., -.249, 1.406};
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
        return V3{.111 * std::sin(a), -.279 - .085 * std::cos(a), 1.327 + .024 * std::cos(a)};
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

// Fabric stations are expensive, including the bending profile and local
// gather. Use a single sample per knot and fit the bisector of the two
// neighbouring chord directions. At closed edges use both seam mates.
void sew(Builder &b, unsigned first, int nu, int nv, bool loop = false) {
    auto item = [&](int i, int j) -> Vertex & { return b.vertices[first + j * (nu + 1) + i]; };
    auto point = [&](int i, int j) { return item(i, j).point.xyz(); };
    for (int j = 0; j <= nv; ++j) {
        for (int i = 0; i <= nu; ++i) {
            V3 centre = point(i, j);
            auto chord = [&](V3 a, V3 c) { return unit(centre - a, {}) + unit(c - centre, {}); };
            V3 du = chord(point(i      ? i - 1
                                : loop ? nu - 1
                                       : 0,
                                j),
                          point(i < nu ? i + 1
                                : loop ? 1
                                       : nu,
                                j));
            V3 dv = chord(point(i, std::max(0, j - 1)), point(i, std::min(j + 1, nv)));
            auto &v = item(i, j);
            v.normal = pack(unit(cross(du, dv), zenith), v.normal.w);
        }
    }
    b.grid(first, nu, nv);
}

struct Ribbon {
    V3 centre, across, normal;
    double width, radius;
};

// Continue the chart around the selvedge. Use centreline arc length
// rather than the shoulder guide so the weave survives tight bends.
template <class Guide> void ribbon(Builder &b, Kit material, int count, Guide guide) {
    constexpr int sides = 14;
    uint32_t first = b.vertices.size();
    double length = 0.;
    V3 last{};
    for (int j = 0; j <= count; ++j) {
        Ribbon f = guide(j);
        if (j) {
            length += fly::length(f.centre - last);
        }
        last = f.centre;
        double w = f.width, r = f.radius, lip = w - r;
        for (int i = 0; i <= sides; ++i) {
            double sign = i <= sides / 2 ? -1. : 1.;
            int k = std::abs(i - sides / 2);
            const double x[] = {0., .61 * w, lip, lip + .7071 * r, w, lip + .7071 * r, lip, 0.};
            const double z[] = {1.26 * r, 1.14 * r, r, .7071 * r, 0., -.7071 * r, -r, -r};
            double u = k <= 2 ? x[k] : k == 7 ? 2 * lip + pi * r : lip + (k - 2) * (.25 * pi * r);
            auto p = f.centre + f.across * (sign * x[k]) + f.normal * z[k];
            b.vertices.push_back({pack(p, clothing),
                                  pack(zenith, 1),
                                  {float(u * sign), float(length), b.part, float(material)}});
        }
    }
    sew(b, first, sides, count, true);
}

// The two dark ZF straps are independent of the pale parachute webs.
// Three longitudinal stations on either side of the pin control the
// clearance as the thicker centre of each belt runs over the roller.
void shoulderBelt(Builder &b, double side, bool outer) {
    constexpr double stations[] = {-.074, -.039, -.014, .011, .036, .065, .09,  .118, .15,  .174,
                                   .198,  .218,  .224,  .229, .234, .239, .244, .249, .254, .260,
                                   .279,  .301,  .321,  .342, .362, .381, .4,   .42,  .443, .466,
                                   .493,  .528,  .556,  .589, .618, .643, .663, .694};
    ribbon(b, outer ? web : safety, int(std::size(stations)) - 1, [&](int j) {
        double t = stations[j];
        Shoulder f = webbing(side, outer, t);
        double arch = outer ? 0. : .0116 * bell((t - .239) / .0098);
        double w = (outer ? .0209 : .0234) *
                   (.70 + .30 * blend(-.074, .095, t) - .26 * blend(.602, .678, t));
        return Ribbon{f.centre + f.normal * arch, f.across, f.normal, w, .00164};
    });
    if (outer) {
        // A doubled section bears on the upper shoulder.
        ribbon(b, doubler, 14, [&](int j) {
            double t = std::lerp(.313, .532, double(j) / 14);
            Shoulder f = webbing(side, true, t);
            double edge = std::min(j, 14 - j);
            double lift = .00436 - .00068 * bell(edge / .77);
            return Ribbon{f.centre + f.normal * lift, f.across, f.normal,
                          .0212 - .0023 * bell(edge / 1.26), .00127};
        });
    } else {
        // Doubled tail returned through the lower eye.
        ribbon(b, tailWeb, 9, [&](int j) {
            double t = std::lerp(.133, .214, double(j) / 9);
            Shoulder f = webbing(side, false, t);
            double lift = .00426 + .00032 * std::sin(pi * j / 9);
            return Ribbon{f.centre + f.normal * lift, f.across, f.normal, .0217, .00142};
        });
    }
}

// A rolled rectangular frame. The first and last points lie on the
// horizontal run where the end tangents meet exactly.
void ringFrame(Builder &b, V3 p, Axes axes, double w, double h, double radius, double bar) {
    std::array<V3, 18> path{};
    unsigned index = 0;
    path[index++] = p + axes.right * w;
    for (int corner = 0; corner < 4; ++corner) {
        double x = corner == 0 || corner == 3 ? w - radius : radius - w;
        double z = corner < 2 ? h - radius : radius - h;
        for (int i = 0; i <= 3; ++i) {
            double a = pi * (corner * 3 + i) / 6;
            path[index++] = p + axes.world({x + radius * std::cos(a), 0, z + radius * std::sin(a)});
        }
    }
    path.back() = path.front();
    b.detail = slide;
    b.sweep(clothing, path, axes.forward, bar, .91 * bar, 8, true);
}

void adjuster(Builder &b, double side) {
    Shoulder attach = webbing(side, false, .239);
    Axes frame{-attach.across, attach.normal, cross(-attach.across, attach.normal)};
    auto at = [&](double x, double y, double z) { return attach.centre + frame.world({x, y, z}); };
    ringFrame(b, at(0, .0064, 0), frame, .0269, .0188, .0052, .00255);
    b.rod(clothing, at(-.027, .0052, 0), at(.027, .0052, 0), .0032, -1, 12);
    for (double sign : {-1., 1.}) {
        b.detail = slide;
        b.rod(clothing, at(sign * .0238, .0052, 0), at(sign * .027, .0052, 0), .0038, .0038, 10);
        b.ellipsoid(clothing, at(sign * .027, .006, 0), {.0029, .0038, .0039}, 9, 5);
    }
    // A soft keeper holds the surplus strap flat below the slide.
    Shoulder lower = webbing(side, false, .173);
    b.detail = keeper;
    auto keeperPath = [&](double t) {
        double angle = pi * (t - .5);
        return lower.centre + lower.across * (.025 * std::sin(angle)) +
               lower.normal * (-.0006 + .0097 * std::pow(std::abs(std::cos(angle)), .19));
    };
    b.sweep(clothing, curve<10>(keeperPath), lower.normal, .0061, .0013, 8, true);
}

void harness(Builder &b) {
    for (double side : {-1., 1.}) {
        shoulderBelt(b, side, true);
        shoulderBelt(b, side, false);
        adjuster(b, side);
        b.detail = liner;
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

// The three applied pockets are cut out of cloth before attachment.
// Bind the seam to the actual triangulated garment in material space,
// including the original bone weights through the elbow and knee.
void patchPocket(Builder &b, unsigned fabric, int nu, int nv, bool arm, bool port) {
    const bool narrow = arm || !port;
    const int across = narrow ? 6 : 14, down = 17;
    const double w = arm ? .371 : .486;
    const double hx = narrow ? .018 : .059, hy = narrow ? .064 : .066;
    const double ox = arm ? .285 : port ? .232 : .298, oy = arm ? -.196 : -.135;
    const double ca = !arm && !port ? .93397 : 1., sa = !arm && !port ? .35735 : 0.;
    const float kind = narrow ? pencils : gloveBag;
    auto knot = [&](int i, int j) -> const Vertex & {
        return b.vertices[fabric + j * (nu + 1) + i];
    };
    auto attach = [&](double x, double y, double h) {
        double u = (ox + ca * x - sa * y) * (nu / w), v = oy + sa * x + ca * y;
        int i = std::clamp(int(u), 0, nu - 1), lo = 0, hi = nv;
        while (hi - lo > 1) {
            int m = (lo + hi) / 2;
            if (knot(0, m).param.y < v) {
                lo = m;
            } else {
                hi = m;
            }
        }
        double s = u - i,
               t = (v - knot(i, lo).param.y) / (knot(i, hi).param.y - knot(i, lo).param.y);
        auto &a = knot(i, lo), &c = knot(i + 1, hi), &m = s > t ? knot(i + 1, lo) : knot(i, hi);
        double l = 1 - std::max(s, t), r = std::min(s, t), f = std::abs(s - t);
        V3 p = a.point.xyz() * l + c.point.xyz() * r + m.point.xyz() * f;
        V3 n = unit(a.normal.xyz() * l + c.normal.xyz() * r + m.normal.xyz() * f);
        double part = a.param.z * l + c.param.z * r + m.param.z * f;
        return Vertex{
            pack(p + n * h, clothing), pack(n, 1), {float(x), float(y), float(part), kind}};
    };
    unsigned start = b.vertices.size();
    for (int j = 0; j <= down; ++j) {
        for (int i = 0; i <= across; ++i) {
            double u = 2. * i / across - 1., v = double(j) / down;
            double top = 2 * hy * v;
            double x = hx * u;
            double y = top - hy + .0018 * bell(top / .018) * (1 - u * u);
            double crown = (1 - u * u) * blend(1., .73, v);
            double opening = (narrow ? .0036 : .0064) * bell(top / .023);
            double slack = (narrow ? .0014 : .0028) * (1 + .53 * std::sin(7 * u + v * 4));
            double tug = .0012 * std::sin(10. * v + 3.1 * u) * bell((u - .39) / .33);
            double h = .00165 + crown * (opening + slack + tug);
            b.vertices.push_back(attach(x, y, h));
        }
    }
    sew(b, start, across, down);
    // Fold the cloth into the turned seam and down the inside of the
    // opening. Split the face normals to retain the rolled edge.
    auto finish = [&](int i, int j, int di, int dj, int count) {
        unsigned edge = b.vertices.size();
        for (int k = 0; k < 2; ++k) {
            for (int t = 0; t <= count; ++t) {
                Vertex v = b.vertices[start + (j + dj * t) * (across + 1) + i + di * t];
                if (k) {
                    v = attach(v.param.x, v.param.y, -.00015);
                }
                v.param.w = turned;
                v.normal.w = k ? .18f : .79f;
                b.vertices.push_back(v);
            }
        }
        sew(b, edge, count, 1);
    };
    finish(0, 0, 0, 1, down);
    finish(0, down, 1, 0, across);
    finish(across, down, 0, -1, down);
    finish(across, 0, -1, 0, across);
}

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
            double h = .207;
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
        double weight = blend(-.167, .167, d) + blend(c - .083, c - .015, d);
        v.param.z = float(arm.index + .25 * weight);
    }
    if (arm.index == 8) {
        patchPocket(b, first, 16, 36, true, true);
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
    // Digit centres from index to little finger with anatomical interdigital
    // spacing and slightly oval cross-sections so adjacent gloved fingers
    // never interpenetrate. Knuckle ridges project primarily dorsally, and
    // proximal roots emerge tangentially from the gauntlet metacarpal arch.
    b.detail = finger;
    constexpr double offsets[]{27.5, 6.5, -13.8, -32.2};
    constexpr double halfW[]{9.7, 9.9, 9.3, 8.3};
    constexpr double halfD[]{10.0, 10.3, 9.7, 8.7};
    constexpr double startA[]{-.32, -.34, -.36, -.38};
    constexpr double stickReach[]{2.72, 3.00, 2.84, 2.48};
    constexpr double throttleReach[]{2.60, 2.66, 2.54, 2.28};
    const double *reach = fit.left ? throttleReach : stickReach;
    for (int i = 0; i < 4; ++i) {
        b.patch(
            clothing, 10, 16,
            [&](double u, double v) {
                double q = 2 * pi * u;
                double f = blend(.875, 1., v);
                double a = std::lerp(startA[i], reach[i], v) + .073 * f;
                double ca = std::cos(a), sa = std::sin(a);
                double transverse = std::sin(q), outward = std::cos(q);
                double dorsal = .5 + .5 * outward;
                double mcp = bell((v - .17) / .085);
                double ridge = bell((v - .41) / .078) + .70 * bell((v - .68) / .062);
                double tip = std::cos(.5 * pi * std::max(0., 8 * v - 7));
                double root = .88 + .12 * blend(0., .16, v);
                double rw = halfW[i] * root * (1. - .14 * v + .015 * ridge) * tip;
                double rd = halfD[i] * root *
                            (1. - .11 * v + .075 * ridge * dorsal + .040 * mcp * dorsal) * tip;
                // Gentle palmar pad compression against the solid handle.
                double palmFlat = 1. - .06 * (1. - dorsal) * blend(.18, .45, v);
                double barrel = fit.left ? 23.6 : 20.3;
                double r = barrel + halfD[i] * (1. - .05 * v) + .85 * ridge + .45 * mcp;
                // Clear the forward brake lever on the control column.
                r += (fit.left ? .4 : 6.6) * bell((a - 1.65) / .48);
                // Ease only the dorsal root inside the gauntlet palm so the
                // palmar face stays clear of the handle while no butt edge shows.
                r -= 1.3 * dorsal * bell(v / .13);
                r += outward * rd * palmFlat;
                double z =
                    offsets[i] * (1. - .035 * v) + rw * transverse - .8 * std::sin(pi * v);
                return fit.hand(r * ca, r * sa, z);
            },
            !fit.left, true);
    }
    // Purpose-built opposing thumb for each control: on the vertical column
    // the thumb rises along the upper-aft-port shoulder directly beneath the
    // recessed button guard; on the horizontal throttle it wraps cleanly under
    // the aft-inboard barrel clear of both the inboard flange and central stalk.
    const Loft<7> stickThumb({{{0., {24, -36, 9}},
                               {.16, {15, -34, 15.5}},
                               {.34, {4, -31.5, 22.5}},
                               {.52, {-8, -29.5, 28}},
                               {.70, {-18.5, -24.5, 30.5}},
                               {.86, {-25.5, -16, 31}},
                               {1., {-28.0, -7.5, 30}}}});
    const Loft<7> throttleThumb({{{0., {25, -36, 12}},
                                  {.16, {16, -35, 20}},
                                  {.34, {4, -34, 27}},
                                  {.52, {-10, -32.5, 28.5}},
                                  {.70, {-22.5, -25.5, 26.5}},
                                  {.86, {-30.5, -14.5, 22.5}},
                                  {1., {-33.5, -4.5, 19}}}});
    auto local = [&](double t) { return fit.left ? throttleThumb(t) : stickThumb(t); };
    auto bent = [&](double t) {
        V3 p = local(t);
        return fit.hand(p.x, p.y, p.z);
    };
    b.detail = thumbSkin;
    b.patch(
        clothing, 12, 16,
        [&](double u, double v) {
            V3 p = local(v);
            V3 world = fit.hand(p.x, p.y, p.z);
            V3 axis = unit(bent(std::min(1., v + .015)) - bent(std::max(0., v - .015)));
            // Orient dorsal (+up, u=0) radially away from the grip axis so the
            // worn palmar pad (-up, u=0.5) faces directly into the handle and
            // side seams (+/-r) lie along the radial/ulnar borders of the thumb.
            V3 outLocal = unit(V3{p.x, p.y, fit.left ? 3. : 9.});
            V3 outWorld = fit.hand(p.x + outLocal.x, p.y + outLocal.y, p.z + outLocal.z) - world;
            V3 dorsal = unit(outWorld - axis * dot(outWorld, axis));
            V3 r = unit(cross(axis, dorsal));
            V3 up = cross(r, axis);
            double a = 2 * pi * u;
            double sa = std::sin(a), ca = std::cos(a);
            double dorsalSide = .5 + .5 * ca;
            double ip = bell((v - .66) / .08);
            double thenar = bell((v - .16) / .20);
            double tip = std::cos(.5 * pi * std::max(0., 8 * v - 7));
            double root = .62 + .38 * blend(0., .22, v);
            double baseR = (.0108 + .0028 * thenar) * (1. - .11 * v) * root * tip;
            double rWidth = baseR * (1.04 + .02 * ip);
            double rDepth = baseR * (.88 + .08 * ip * dorsalSide) *
                            (1. - .07 * (1. - dorsalSide) * blend(.25, .55, v));
            return world + r * (sa * rWidth) + up * (ca * rDepth);
        },
        false, true);
}

void gauntlet(Builder &b, const Limb &arm) {
    Grasp fit{arm.index == 8};
    double base = fit.left ? 8. : 39.;
    double lift = fit.left ? 3.5 : 0.;
    const Loft<13> shape({{{-163, {base, 54, 56}},
                           {-155, {base, 54, 55}},
                           {-125, {base, 48, 50}},
                           {-99, {base, 39, 44}},
                           {-76, {base, 31, 39}},
                           {-60, {base * .79 + 5, 26, 39}},
                           {-47, {base * .5 + 13, 23, 41}},
                           {-35, {26.5 + lift, 20.5, 43.5}},
                           {-22, {30.8 + lift, 15.5, 44.5}},
                           {-10, {32.2 + lift, 11.6, 43.8}},
                           {1, {31.4 + lift, 10.0, 42.5}},
                           {6, {30.8 + lift, 7.6, 40.2}},
                           {10, {29.8 + lift, 3.8, 35.0}}}});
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
            // Gently broaden the metacarpal dorsal arch toward a smooth
            // superellipse so the index and pinky knuckles sit flush with
            // the back of the glove while keeping continuous curvature.
            double sq = 1. / std::sqrt(std::sqrt(z * z * z * z + outer * outer * outer * outer));
            double arch = std::lerp(1., sq, .50 * blend(-60, -12, y) * (1. - .5 * blend(1, 10, y)));
            double zb = z * arch, ob = outer * arch;
            double gather = bell((y + 64) / 20);
            double crease = 2.6 * gather * std::sin(4 * a + y * .16) +
                            1.1 * bell((y + 10) / 20) * std::sin(a * 4) * (1. - blend(0, 10, y));
            crease += 2.1 * bell((y + 125) / 43) * std::sin(3 * a + y * .062);
            // Smooth C-infinity palmar-radial thenar fullness around a ~= 2.35 rad.
            double da = std::remainder(a - 2.35, 2 * pi);
            double thenar = 2.4 * bell((y + 34) / 16) * bell(da / .72);
            double sideWidth = zb * (d.z + crease) + .55 * thenar;
            double height = ob * (d.y + crease) - thenar;
            // Real dorsal metacarpals slope gently from index (+z) to pinky (-z),
            // leaving the palmar side flat and clear of the control grip.
            double slope = (1.4 * z - 1.5 * z * z) * (.5 + .5 * outer) * blend(-45, 0, y);
            V3 cuff = arm.end + (f * (y + 68) + side * sideWidth + normal * height) * .001;
            V3 palm = fit.hand(d.x + height + slope, y, -2.5 + sideWidth);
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

// The curvature of the bent centreline packs the inner lengths together,
// while the outside over the knee stays taut. Each compressed ridge
// returns the displaced cloth into adjacent troughs, with zero signed
// cross-section integral. The strongest fan meets the two side seams.
double pleat(double x, double width) {
    double t = x / width;
    if (std::abs(t) > 3) {
        return 0;
    }
    return bell(t) * (1. - 2. * t * t);
}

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
    constexpr int nu = 24, nv = 60;
    const double side = std::copysign(1., legPose.root.x);
    constexpr double h = .136;
    const double curvature = std::acos(dot(upper, lower)) / (2 * h);
    for (int j = 0; j <= nv; ++j) {
        double x = profile.position(double(j) / nv);
        double t = std::clamp(.5 + .5 * x / h, 0., 1.);
        double y = h * t * t + std::max(0., x - h);
        V3 centre = legPose.joint + upper * (x - y) + lower * y;
        V3 tangent = unit(upper * (1 - t) + lower * t);
        centre.x += side * (.017 * bell((x + .170) / .146) + .004 * bell(x / .096));
        V3 d = profile(x);
        float part = float(9. + .25 * blend(-.119, .119, x));
        for (int i = 0; i <= nu; ++i) {
            double u = double(i) / nu;
            double inner = std::cos(u * 2 * pi), outer = std::sin(u * 2 * pi);
            double o = outer * side;
            double compression = curvature * d.y * (.55 + .45 * inner);
            double slack = .068 / pi * std::sqrt(.32 * compression);
            double stack = pleat(x + .106 + .057 * o + .024 * inner, .025) -
                           .78 * pleat(x + .043 - .022 * o + .013 * inner, .020) +
                           .87 * pleat(x - .020 + .031 * o, .023) -
                           .72 * pleat(x - .084 - .033 * o - .009 * inner, .027);
            double bend = slack * stack;
            double gather = .0051 * pleat(x - .158 + .040 * o - .034 * inner, .028) -
                            .0061 * pleat(x - .199 - .028 * o - .028 * inner, .023) +
                            .0048 * pleat(x - .248 + .029 * o, .023);
            double tension = .0052 * pleat(x + .239 - .074 * o, .027) -
                             .0059 * pleat(x + .318 + .061 * o + .020 * inner, .023) +
                             .0041 * pleat(x + .174 + .091 * o, .031);
            double wrinkle = bend + gather + tension * blend(.28, -.48, inner);
            double knee = .017 * bell(x / .075) * (.28 - inner);
            V3 cloth = centre + axis * (outer * (d.x + wrinkle)) +
                       cross(axis, tangent) * (inner * (d.y + wrinkle + knee));
            double out = std::abs(cloth.x);
            if (out > .190 && cloth.y < .135) {
                double seated = .190 + .012 * std::tanh((out - .190) / .012);
                cloth.x =
                    std::copysign(std::lerp(seated, out, blend(.080, .135, cloth.y)), cloth.x);
            }
            b.vertices.push_back(
                {pack(cloth, clothing), pack(zenith, 1), {float(u), float(x), part, slacks}});
        }
    }
    sew(b, first, nu, nv, true);
    patchPocket(b, first, nu, nv, false, side < 0);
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
    portrait::append(*this);
    faceEnd = indices.size();
    spectacles::mount(*this);
}

void Builder::crew() {
    occlusion = 1;
    part = 6.5;
    coverall(*this);
    flotation(*this);
    harness(*this);
    part = 0;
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
