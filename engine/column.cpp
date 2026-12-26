#include "cockpit.hpp"

namespace fly::wyvern {
namespace {
// Offsets and section dimensions in millimetres. The body-space grip
// centres and axes are shared with cockpit_motion.glsl and the crew.
constexpr V3 stickCentre{0., .145, 1.097};
constexpr V3 throttlePivot{-.292, .056, .862};
constexpr Axes alongX{north, zenith, east};
constexpr Axes facingAft{east, zenith, -north};

constexpr V3 mm(double x, double y, double z) {
    return {.001 * x, .001 * y, .001 * z};
}

struct Ring {
    double z, radius, depth{}, x{}, y{};

    V3 point(V3 d) const { return {x + radius * d.x, y + (depth > 0 ? depth : radius) * d.y, z}; }
};

// A small lathed or superelliptical loft. Share each meridian, use the
// 2D implicit profile gradient and the local meridian tangent for normals.
// Two rings at equal height turn the lip onto a flat closing face.
void form(Builder &b, Finish finish, V3 origin, Axes axes, std::initializer_list<Ring> rings,
          int sides = 12, bool square = false) {
    uint32_t base = b.vertices.size();
    int count = int(rings.size());
    const Ring *r = rings.begin();
    // Knurl coordinates must interpolate to U=1 across the last facet.
    bool seam = finish == rocker && b.detail == 15;
    auto i = [&](int row, int col) { return base + col * count + row; };
    for (int k = 0; k < sides + seam; ++k) {
        double a = 2 * pi * (k == sides ? 0 : k) / sides;
        V3 d{std::cos(a), std::sin(a), 0};
        V3 gradient = d;
        if (square) {
            V3 d2 = hadamard(d, d);
            d *= 1. / std::sqrt(std::sqrt(norm2(d2)));
            gradient = hadamard(d2, d);
        }
        for (int j = 0; j < count; ++j) {
            V3 g = gradient;
            V3 p = r[j].point(d);
            V3 t{};
            if (j > 0) {
                t += unit(p - r[j - 1].point(d));
            }
            if (j + 1 < count) {
                t += unit(r[j + 1].point(d) - p);
            }
            g.x /= r[j].radius;
            g.y /= r[j].depth > 0 ? r[j].depth : r[j].radius;
            V3 n = unit({g.x * t.z, g.y * t.z, -dot(g, t)});
            b.vertices.push_back({pack(origin + axes.world(.001 * p), finish),
                                  pack(axes.world(n), b.occlusion),
                                  {float(k) / sides, float(j) / (count - 1), b.part, b.detail}});
            if (j > 0 && k < sides) {
                int next = (k + 1 == sides && !seam) ? 0 : k + 1;
                auto u = i(j - 1, k), v = i(j - 1, next), w = i(j, next), s = i(j, k);
                b.indices.insert(b.indices.end(), {u, v, w, u, w, s});
            }
        }
    }
    for (int k = 1; k < sides - 1; ++k) {
        if (r[0].z == r[1].z) {
            b.indices.insert(b.indices.end(), {i(0, 0), i(0, k + 1), i(0, k)});
        }
        int j = count - 1;
        if (r[j].z == r[j - 1].z) {
            b.indices.insert(b.indices.end(), {i(j, 0), i(j, k), i(j, k + 1)});
        }
    }
}

constexpr V3 column(double x, double y, double z) {
    return stickCentre + mm(x, y, z);
}

void stick(Builder &b) {
    // Socket and swivel. The ball remains centred on the two-axis pivot.
    b.occlusion = .68;
    b.box(seatFrame, column(0, 0, -799), mm(52, 53, 6));
    form(b, panel, stickCentre, {},
         {{-795, 49}, {-787, 49}, {-783, 44}, {-631, 32}, {-625, 34}, {-620, 33}, {-617, 24}});
    b.part = 3;
    b.occlusion = .82;
    form(b, instrument, stickCentre, {},
         {{-626, 13}, {-616, 25}, {-602, 29}, {-587, 26}, {-577, 19}, {-573, 17}});
    // The locking-gear diagram on p. 19 shows a deep longitudinal
    // enclosure below the hinge. Leave room beside it for the knees.
    form(b, instrument, stickCentre, {},
         {{-581, 17, 24}, {-549, 17, 25}, {-245, 16, 25}, {-234, 17, 22}, {-229, 17, 20}}, 10,
         true);
    b.box(seatFrame, column(0, -25, -398), mm(5, 1, 150));
    form(b, leather, stickCentre, {},
         {{-627, 39},
          {-612, 43},
          {-584, 39},
          {-561, 26, 31},
          {-557, 29, 34},
          {-553, 28, 33},
          {-549, 18, 26}});
    // A.P. 4272C I §20. Transverse pin and covered joint in the locked
    // flight position. The brake pipe bends toward the port side below it.
    form(b, instrument, stickCentre, {},
         {{-237, 17, 23},
          {-234, 18, 24},
          {-229, 18, 24},
          {-172, 18, 24},
          {-165, 17, 21},
          {-160, 16, 17},
          {-93, 16, 17}});
    form(b, seatFrame, column(0, 0, -201), alongX,
         {{-20, 7}, {-20, 11}, {-17, 16}, {17, 16}, {20, 11}, {20, 7}});
    b.box(panel, column(0, -21, -193), mm(15, 5, 28));
    b.box(steel, column(0, -26, -193), mm(5, 2, 15));
    b.rod(steel, column(0, -26, -208), column(0, -33, -234), .0035, .004, 8);
    for (double side : {-1., 1.}) {
        cockpitBolt(b, column(20 * side, 0, -201), side * east, .005);
        cockpitBolt(b, column(8 * side, -26, -214), -north, .0031);
    }
    b.rod(steel, column(-13, -27, -171), column(13, -27, -171), .003, .003, 8);
    b.sweep(dark,
            std::array{column(0, 28, -78), column(-3, 29, -131), column(-12, 24, -185),
                       column(-16, 19, -227), column(-19, -7, -258), column(-14, -24, -378),
                       column(-14, -24, -496), column(-28, -15, -574)},
            north, .0036, .0036, 6);
    for (double z : {-286., -462.}) {
        double x = z > -350 ? -17 : -14, y = z > -350 ? -11 : -24;
        b.rod(seatFrame, column(x, y, z), column(x, y, z + 6), .006, .006, 7);
    }

    // Moulded palm stop, crinkle finish grip and the slim forward lever.
    // The upper end inclines to port as in Part VI, Fig. 2.
    b.occlusion = .92;
    form(b, instrument, stickCentre, {},
         {{-101, 16},
          {-101, 19},
          {-98, 21},
          {-64, 22, 23, 4},
          {-57, 28, 27, 5},
          {-52, 30, 28, 6},
          {-49, 28, 26, 6},
          {-49, 17, 15, 6}},
         16);
    b.detail = 15;
    size_t wrap = b.vertices.size();
    form(b, rocker, stickCentre, {},
         {{-51, 24, 22, 6},
          {-40, 20, 19, 5.5},
          {-17, 20, 19, 2.5},
          {0, 20, 19},
          {32, 19, 19, -5, 2},
          {52, 18, 19, -8, 6}},
         16);
    // The crinkled grip runs across the handle, whereas the thumb catch
    // and damper below have longitudinal flutes. Lay the ridges into the
    // same knurl chart at build time, about 2.8 mm apart.
    for (size_t j = wrap; j < b.vertices.size(); ++j) {
        auto &v = b.vertices[j];
        double a = 2 * pi * v.param.x;
        double z = v.point.z - stickCentre.z;
        v.param.x = float(z * 10 + .5 + .008 * std::sin(3 * a) + .005 * std::sin(5 * a));
    }
    b.detail = 0;
    b.box(instrument, column(1, 21, -77), mm(9, 10, 17));
    b.sweep(steel,
            std::array{column(0, 26, -72), column(4, 26, -55), column(2, 22, -32),
                       column(-1, 21.5, -9), column(-4, 22, 14), column(-6, 23, 26)},
            east, .0022, .0045, 8, true);
    for (double side : {-1., 1.}) {
        cockpitBolt(b, column(1 + 9 * side, 25, -75), side * east, .0045);
    }

    // The first edition of A.P. 4272C Fig. 2 shows the asymmetric bright
    // guard, recessed thumb button and exposed edges of both covers.
    V3 head = column(-11, 8, 43);
    form(b, rocker, head, {},
         {{-3, 15, 16},
          {-3, 19, 20},
          {1, 21, 23},
          {10, 24, 29, -2, 1},
          {20, 24, 32, -2, 2},
          {36, 24, 31, -2, 2},
          {41, 22, 29, -2, 2},
          {41, 17, 24, -2, 2}},
         16, true);
    for (double side : {-1., 1.}) {
        V3 cover = head + mm(-2 + side * 11, 3, 41);
        // A rolled, lifted edge above the thumb and a pivot through the
        // forward lugs. The narrower top leaves the two lids independent.
        form(b, instrument, cover, {},
             {{-4, 10.6, 24},
              {1, 10.6, 24},
              {5, 10.3, 24, 0, -1},
              {9, 9.5, 21, 0, -3},
              {10, 7.5, 19, 0, -4},
              {10, 6, 17, 0, -4}},
             12, true);
        b.sweep(steel,
                std::array{cover + mm(-7, -22, 3), cover + mm(-5, -24, 4), cover + mm(0, -25, 4),
                           cover + mm(5, -24, 4), cover + mm(7, -22, 3)},
                zenith, .0008, .0011, 5);
        b.rod(steel, cover + mm(-9, 22, 3), cover + mm(9, 22, 3), .0034, .0034, 8);
        cockpitBolt(b, head + mm(-2 + side * 23.8, 9, 29), side * east, .0028);
    }
    form(b, instrument, head + mm(-2, 25, 44), alongX,
         {{-22, 1.8}, {-22, 2.3}, {22, 2.3}, {22, 1.8}}, 8);
    V3 button = head + mm(-10, -27, 21);
    form(b, steel, button, facingAft, {{-4, 12}, {1, 14}, {3, 13}, {3, 9}});
    form(b, rocker, button, facingAft, {{-1, 9}, {4, 9}, {6, 8}, {6, 5}}, 10);
    // Both ends of the guard enter the casting. Its exposed bow stands
    // proud of the button face, so it remains clear of the moving cap.
    b.sweep(steel,
            std::array{button + mm(-11, 3, 7), button + mm(-11, -6, 9), button + mm(-6, -8, 15),
                       button + mm(11, -8, 8), button + mm(16, -8, -2), button + mm(9, -6, -11),
                       button + mm(7, 0, -11)},
            north, .0017, .0017, 7);
    b.detail = 15;
    form(b, rocker, head + mm(11, -28, 31), alongX,
         {{-7, 4}, {-7, 6}, {-5, 7}, {5, 7}, {7, 6}, {7, 4}}, 10);
    b.detail = 0;
    b.part = 0;
}

constexpr V3 throttle(double x, double y, double z) {
    return throttlePivot + mm(x, y, z);
}

void quadrant(Builder &b) {
    // Part VI Fig. 1. Two cheeks with an open slot for the power lever.
    // The slot runs past the aft flight-idle gate into the ground range.
    constexpr double radius = 83;
    constexpr int steps = 18;
    auto angle = [](double t) { return rad(std::lerp(-66., 48., t)); };
    auto rim = [](double x, double a, double r) {
        return throttle(x, r * std::sin(a), r * std::cos(a));
    };
    b.occlusion = .85;
    for (double side : {-1., 1.}) {
        double x0 = side < 0 ? -40 : 9, x1 = side < 0 ? -9 : 34;
        for (double x : {x0, x1}) {
            b.patch(
                panel, steps, 1,
                [&](double u, double v) {
                    V3 p = rim(x, angle(u), radius);
                    p.z = std::lerp(.850, p.z, v);
                    return p;
                },
                x == x0);
        }
        for (double t : {0., 1.}) {
            b.patch(
                panel, 1, 1,
                [&](double u, double v) {
                    V3 p = rim(std::lerp(x0, x1, u), angle(t), radius);
                    p.z = std::lerp(.850, p.z, v);
                    return p;
                },
                t > 0);
        }
        b.patch(instrument, 1, steps,
                [&](double u, double v) { return rim(std::lerp(x0, x1, u), angle(v), radius); });
        b.patch(steel, 1, steps, [&](double u, double v) {
            return rim(12 * side + (u - .5) * 2.4, angle(v), radius + .35);
        });
    }
    b.box(dark, throttle(0, -6, 1), mm(10, 64, 10));
    for (double a : {rad(-59.), rad(44.)}) {
        b.box(seatFrame, rim(0, a, radius - 7), mm(10, 5, 7), orientation(0, -a));
    }
    // The labels read aft to forward along the arc. Tangent quads stay
    // flush even at the outer letters of the longer words.
    auto label = [&](double x, double a, std::string_view text) {
        constexpr double height = 3.7;
        double pitch = 8.9 * height / (11.44 * radius);
        for (size_t j = 0; j < text.size(); ++j) {
            double t = a + pitch * (double(j) - .5 * (text.size() - 1));
            cockpitLabel(b, rim(x, t, radius + .2), orientation(0, -t).forward, -east,
                         height * .001, text.substr(j, 1));
        }
    };
    auto legend = [&](double a, std::string_view text, std::string_view line) {
        label(line.empty() ? -22 : -24.5, a, text);
        if (!line.empty()) {
            label(-19.5, a, line);
        }
        b.detail = 4;
        b.box(panel, rim(21, a, radius + .35), mm(7, .85, .55), orientation(0, -a));
        b.detail = 0;
    };
    double flight = std::asin(.077 / .140);
    legend(rad(-52), "GROUND", "IDLING");
    legend(-flight, "FLIGHT", "IDLING");
    legend(flight, "TAKE-OFF", {});
    label(25, 0, "H.P. COCK");
    for (double a : {-flight, flight}) {
        Axes guide = orientation(0, -a);
        b.box(instrument, rim(10, a, radius + 1), mm(1.6, 8, 2), guide);
        cockpitBolt(b, rim(28, a * .66, radius), orientation(0, -a * .66).up, .0034);
    }

    // Inboard H.P. cock lever with ivory ball, then the friction damper.
    b.rod(steel, throttle(33, -18, 8), throttle(45, -18, 8), .009, .008, 10);
    b.rod(instrument, throttle(45, -18, 8), throttle(47, -58, 51), .006, .004, 10);
    b.detail = 4;
    form(b, rocker, throttle(47, -58, 51), {},
         {{-11, 3}, {-11, 5}, {-7, 10}, {0, 12}, {7, 10}, {11, 5}, {11, 3}}, 10);
    b.detail = 0;
    form(b, steel, throttlePivot, alongX, {{34, 17}, {39, 17}, {41, 15}, {41, 10}});
    b.detail = 15;
    form(b, rocker, throttlePivot, alongX, {{40, 13}, {43, 14}, {55, 14}, {58, 12}, {58, 7}});
    b.detail = 0;
    cockpitBolt(b, throttle(58, 0, 0), east, .005);
    b.box(rocker, throttle(49, -10, 14), mm(6, 7, 15), orientation(0, .62));
    b.detail = 4;
    b.box(seatFrame, throttle(49, -18.4, 25.7), mm(6, 7, 1.5), orientation(0, .62));
    b.detail = 0;

    // Common X axis through the two end caps. The grip centre follows
    // the same 140 mm lever radius as the left glove.
    b.part = 4;
    b.occlusion = .96;
    b.box(instrument, throttle(0, 0, 68), mm(5, 10, 66));
    b.box(steel, throttle(0, -10, 90), mm(3, .7, 25));
    V3 grip = throttle(0, 0, 140);
    form(b, rocker, grip, alongX,
         {{-45, 16},
          {-45, 21},
          {-43, 25},
          {-39, 26},
          {-36, 24},
          {-33, 23},
          {33, 23},
          {36, 24},
          {39, 26},
          {43, 25},
          {45, 21},
          {45, 16}},
         16);
    form(b, steel, grip, alongX, {{43, 20}, {46, 22}, {48, 21}, {48, 12}}, 14);
    b.detail = 15;
    form(b, rocker, grip, alongX, {{47, 15}, {50, 16}, {56, 16}, {58, 14}, {58, 10.5}}, 14);
    b.detail = 0;
    form(b, steel, grip, alongX, {{58, 10}, {61, 11}, {63, 10}, {63, 8}}, 12);
    form(b, instrument, grip, alongX, {{62, 7}, {63, 7}, {64, 6}, {64, 4}}, 10);
    b.part = 0;
}

void rudder(Builder &b) {
    // The opposing transverse links run into an enclosed central
    // mechanism. The reach wheel belongs to the fixed housing.
    b.occlusion = .68;
    form(b, seatFrame, {0, .571, .292}, {},
         {{0, 35, 80},
          {11, 35, 80},
          {16, 31, 77},
          {200, 31, 77},
          {210, 34, 80},
          {217, 32, 78},
          {220, 27, 73},
          {220, 22, 65}},
         12, true);
    b.box(dark, {0, .571, .465}, mm(35, 67, 25));
    for (double side : {-1., 1.}) {
        cockpitBolt(b, {0, .571 + side * .058, .512}, zenith, .0055);
    }
    V3 adjuster{0, .495, .446};
    b.rod(steel, adjuster, adjuster - north * .027, .011, .011, 8);
    b.detail = 15;
    form(b, rocker, adjuster, facingAft,
         {{16, 16}, {16, 33}, {20, 38}, {30, 38}, {34, 34}, {34, 26}}, 14);
    b.detail = 0;
    form(b, instrument, adjuster, facingAft, {{33, 24}, {35, 23}, {36, 19}, {36, 13}}, 12);
    cockpitBolt(b, adjuster - north * .036, -north, .008);

    Axes axes = orientation(0, -.34);
    for (double side : {-1., 1.}) {
        double x = .130 * side;
        // Flat heel runners above the floor.
        b.box(panel, {x, .55, .3015}, mm(64, 144, 9.5));
        b.box(seatFrame, {x, .55, .313}, mm(62, 142, 2));
        b.part = 5;
        V3 sole{x, .552, .461};
        auto at = [&](double u, double v, double w) { return sole + axes.world(mm(u, v, w)); };
        for (double z : {.452, .478}) {
            b.rod(steel, {.03 * side, .571, z}, {.075 * side, .571, z}, .006, .006, 8);
        }
        for (double edge : {-1., 1.}) {
            b.box(instrument, at(55 * edge, 12, 12), mm(2, 20, 51), axes);
            cockpitBolt(b, at(57 * edge, 11, 37), edge * east, .006);
        }
        // The toe bar and the perforated tread both contact the sole
        // plane. Each lightening hole opens through the folded sheet.
        V3 bar = at(0, 11, 37);
        b.rod(steel, bar - east * .054, bar + east * .054, .0105, .0105, 12);
        b.detail = 7;
        b.sweep(seatFrame, std::array{bar - east * .042, bar + east * .042}, axes.up, .011, .011,
                12, true);
        b.box(seatFrame, at(0, 2, -25), mm(53, 2, 14), axes);
        b.box(seatFrame, at(0, 2, 20), mm(53, 2, 5), axes);
        for (double cx : {-39.75, -13.25, 13.25, 39.75}) {
            b.patch(
                seatFrame, 8, 1,
                [&](double u, double v) {
                    double c = std::cos(2 * pi * u), s = std::sin(2 * pi * u);
                    double f = 1. / std::max(std::abs(c), std::abs(s));
                    return at(cx + c * std::lerp(7., 13.25 * f, v), 0,
                              2 + s * std::lerp(7., 13. * f, v));
                },
                true, true);
            b.detail = 0;
            b.patch(
                instrument, 8, 1,
                [&](double u, double v) {
                    return at(cx + 7 * std::cos(2 * pi * u), 4 * v, 2 + 7 * std::sin(2 * pi * u));
                },
                false, true);
            b.detail = 7;
        }
        b.detail = 0;
        b.part = 0;
    }
}

} // namespace

void controls(Builder &b) {
    const float part = b.part, detail = b.detail, occlusion = b.occlusion;
    b.part = b.detail = 0;
    stick(b);
    quadrant(b);
    rudder(b);
    b.part = part;
    b.detail = detail;
    b.occlusion = occlusion;
}
} // namespace fly::wyvern
