#include "cockpit.hpp"
#include "../shaders/cockpit_lamps.inc"

namespace fly::wyvern {
namespace {
// In-plane coordinates x to the right and y up. Positive height extrudes
// towards the pilot. This basis also works on the angled side consoles.
struct Surface {
    V3 c, r, u, n;

    Surface(V3 centre, V3 right, V3 up)
        : c(centre), r(unit(right, east)), u(unit(up, zenith)), n(unit(cross(r, u))) {}

    Surface(V3 centre, Axes axes) : Surface(centre, axes.right, axes.up) {}

    V3 at(double x, double y, double h = 0) const { return c + r * x + u * y + n * h; }

    Surface shifted(double x, double y, double h = 0) const { return {at(x, y, h), r, u}; }

    Axes axes() const { return {r, -n, u}; }
};

struct Section {
    double radius, h, radial, front;
};

void turned(Builder &b, Finish finish, Surface m, double radius, int sides,
            std::initializer_list<Section> sections) {
    uint32_t base = b.vertices.size();
    b.vertices.resize(base + sections.size() * (sides + 1));
    for (int i = 0; i <= sides; ++i) {
        double f = double(i) / sides, t = f * (2 * pi);
        V3 radial = m.r * std::cos(t) + m.u * std::sin(t);
        size_t k = base + i;
        for (auto s : sections) {
            V3 point = m.c + (radial * s.radius + m.n * s.h) * radius;
            V3 normal = unit(radial * s.radial + m.n * s.front, m.n);
            b.vertices[k] = {pack(point, finish),
                             pack(normal, b.occlusion),
                             {float(f),
                              (b.detail == 34 || b.detail == 38) ? float(s.h) : float(s.h * radius),
                              b.part, b.detail}};
            k += sides + 1;
        }
    }
    b.grid(base, sides, int(sections.size() - 1));
}

void disk(Builder &b, Finish finish, Surface m, double radius, int sides) {
    uint32_t base = b.vertices.size();
    auto add = [&](double x, double y) {
        b.vertices.push_back({pack(m.at(x * radius, y * radius), finish),
                              pack(m.n, b.occlusion),
                              {float(.5 + .5 * x), float(.5 + .5 * y), b.part, b.detail}});
    };
    add(0, 0);
    for (int i = 0; i < sides; ++i) {
        double t = i * (2 * pi / sides);
        add(std::cos(t), std::sin(t));
        b.indices.insert(b.indices.end(), {base, base + 1 + i, base + 1 + (i + 1) % sides});
    }
}

// One convex perimeter provides both a flat cast face and its rolled
// edge. Do not generate any back faces buried in the next panel.
template <class F>
void plate(Builder &b, Finish finish, Surface m, int count, double thickness, F edge,
           double uvScale = 1.) {
    uint32_t base = b.vertices.size();
    b.vertices.push_back({pack(m.c, finish), pack(m.n, b.occlusion), {0, 0, b.part, b.detail}});
    for (int i = 0; i < count; ++i) {
        V3 p = edge(i);
        V3 radial = unit(cross(edge((i + 1) % count) - edge((i + count - 1) % count), m.n));
        V3 d = p - m.c;
        F4 param = {float(dot(d, m.r) * uvScale), float(dot(d, m.u) * uvScale), b.part, b.detail};
        b.vertices.push_back({pack(p, finish), pack(m.n, b.occlusion), param});
        b.vertices.push_back({pack(p, finish), pack(unit(radial + m.n), b.occlusion), param});
        b.vertices.push_back({pack(p - m.n * thickness, finish), pack(radial, b.occlusion), param});
        uint32_t a = base + 1 + 3 * i, c = base + 1 + 3 * ((i + 1) % count);
        b.indices.insert(b.indices.end(), {base, a, c, a + 1, a + 2, c + 2, a + 1, c + 2, c + 1});
    }
}

void rounded(Builder &b, Finish finish, Surface m, double x, double y, double thickness,
             double corner) {
    plate(
        b, finish, m, 32, thickness,
        [&](int i) {
            int quadrant = i / 8;
            double t = (quadrant + (i % 8) / 7.) * (pi * .5);
            double cx = quadrant == 0 || quadrant == 3 ? x - corner : corner - x;
            double cy = quadrant < 2 ? y - corner : corner - y;
            return m.at(cx + std::cos(t) * corner, cy + std::sin(t) * corner);
        },
        b.detail == 33 ? 1. / x : 1.);
}

// Front grid and four edge strips. A giant triangle fan cannot resolve
// the lighting variation next to the rim or mounting screws.
template <class F>
void sheet(Builder &b, Finish finish, Surface m, int nx, int ny, double depth, F point) {
    b.patch(finish, nx, ny, point);
    b.patch(finish, nx, 1,
            [&](double u, double v) { return point(u, 0.) - m.n * (depth * (1 - v)); });
    b.patch(finish, nx, 1,
            [&](double u, double v) { return point(1. - u, 1.) - m.n * (depth * (1 - v)); });
    b.patch(finish, ny, 1,
            [&](double u, double v) { return point(0., 1. - u) - m.n * (depth * (1 - v)); });
    b.patch(finish, ny, 1,
            [&](double u, double v) { return point(1., u) - m.n * (depth * (1 - v)); });
}

void knob(Builder &b, Surface m, double radius, int style = 15) {
    b.detail = 8;
    turned(b, steel, m, radius, 12,
           {{1, 0, 1, 0}, {1, .27, 1, .2}, {.85, .33, 0, 1}, {.45, .33, 0, 1}});
    b.detail = style == 15 ? 39 : style;
    turned(b, rocker, m, radius, 40,
           {{.61, .12, 1, 0},
            {.61, .7, 1, 0},
            {.99, .86, .62, -.69},
            {1, 1.81, 1, .21},
            {.86, 1.94, .26, 1}});
    b.detail = style == 15 ? 37 : style;
    disk(b, rocker, m.shifted(0, 0, 1.94 * radius), .86 * radius, 40);
    b.detail = 0;
}

// The square instrument casting is hollow under the glass. A radial
// strip around the actual cutout keeps the visibility samples close
// to the visible surface, even on a narrow flange between two bores.
void flange(Builder &b, Surface mount, double radius) {
    constexpr double width = .984, corner = .221, inner = .934;
    constexpr double angles[] = {0., 27., 38., 41., 43., 45., 47., 49., 52., 63.};
    uint32_t base = b.vertices.size();
    constexpr int n = 4 * int(std::size(angles));
    for (int i = 0; i < n; ++i) {
        double angle = rad(90. * (i / std::size(angles)) + angles[i % std::size(angles)]);
        double x = std::cos(angle), y = std::sin(angle);
        double a = std::abs(x), c = std::abs(y), d = width / std::max(a, c);
        if (d * std::min(a, c) > width - corner) {
            double mid = (width - corner) * (a + c);
            d = mid + std::sqrt(std::max(0., mid * mid - 2 * (width - corner) * (width - corner) +
                                                 corner * corner));
        }
        V3 edge = unit(mount.r * std::copysign(std::max(0., a * d - width + corner), x) +
                       mount.u * std::copysign(std::max(0., c * d - width + corner), y));
        auto add = [&](double distance, double h, V3 normal) {
            V3 point = mount.at(x * distance * radius, y * distance * radius, h * radius);
            F4 param{float(x * distance / width), float(y * distance / width), b.part, b.detail};
            b.vertices.push_back({pack(point, instrument), pack(normal, b.occlusion), param});
        };
        add(inner, 0, mount.n);
        add(d - .014, 0, mount.n);
        add(d, -.014, edge);
        add(d, -.075, edge);
        uint32_t j = base + 4 * i, k = base + 4 * ((i + 1) % n);
        for (int p = 0; p < 3; ++p) {
            b.indices.insert(b.indices.end(),
                             {j + p, j + p + 1, k + p + 1, j + p, k + p + 1, k + p});
        }
    }
}

void gauge(Builder &b, Face face, Surface m, double radius) {
    int sides = radius > .040 ? 72 : radius >= .034 ? 56 : 40;
    b.detail = 0;
    Surface mount = m.shifted(0, 0, .071 * radius);
    for (int x : {-1, 1}) {
        for (int y : {-1, 1}) {
            if (face == radioHeight && x == y) {
                Surface centre = m.shifted(.76 * radius * x, .76 * radius * y, .106 * radius);
                knob(b, centre, .193 * radius);
                cockpitLabel(b, centre.at(0, 0, .375 * radius), m.r, m.u, .057 * radius,
                             x > 0 ? "RANGE" : "ON");
            } else {
                cockpitBolt(b, mount.at(.755 * radius * x, .755 * radius * y), mount.n,
                            std::min(.0031369, .079 * radius), true);
            }
        }
    }
    // Rolled metal lip, blackened inner step and recessed crystal. The
    // ring is continuous at grazing angles even through a narrow zoom.
    b.detail = face == airspeed ? 38 : 34;
    turned(b, instrument, m, radius, sides,
           {{.949, .059, 1, 0},
            {.955, .144, 1, .1},
            {.949, .178, .6, 1},
            {.927, .254, 1, .07},
            {.901, .294, .31, 1},
            {.864, .294, -.19, 1},
            {.832, .26, -1, .27},
            {.814, .163, -1, .06}});
    if (face == undercarriage) {
        Surface centre = m.shifted(0, 0, .181 * radius);
        b.detail = 1;
        turned(b, rocker, centre, .186 * radius, 14,
               {{1, 0, 1, 0}, {.96, .97, 1, .2}, {.8, 1.3, .51, .89}, {.42, 1.45, .21, 1}});
        disk(b, rocker, centre.shifted(0, 0, .27 * radius), .079 * radius, 14);
    }
    b.detail = face;
    disk(b, dial, m.shifted(0, 0, .176 * radius), .82 * radius, sides);
    if (face == altimeter || face == contactHeight || face == compassCard) {
        knob(b, m.shifted(.285 * radius, -.953 * radius, .13 * radius), .159 * radius);
    }
    b.detail = 33;
    flange(b, mount, radius);
    b.detail = 0;
}

void lamp(Builder &b, Surface m, double radius, int kind) {
    b.detail = 0;
    turned(b, instrument, m, radius, 16,
           {{1, 0, 1, 0}, {.99, .65, 1, .2}, {.85, .77, .24, 1}, {.68, .78, -.2, 1}});
    b.detail = kind;
    turned(b, light, m, radius, 16,
           {{.72, .72, 1, .1}, {.66, .94, .7, .7}, {.44, 1.088, .33, 1}, {.2, 1.136, .16, 1}});
    disk(b, light, m.shifted(0, 0, 1.136 * radius), .2 * radius, 16);
    b.detail = 0;
}

void button(Builder &b, Surface m, double radius, int paintCode) {
    b.detail = 8;
    turned(b, steel, m, radius, 16,
           {{1, 0, 1, 0}, {1, .22, 1, .1}, {.91, .37, .31, 1}, {.64, .37, 0, 1}});
    b.detail = paintCode;
    turned(b, rocker, m, radius, 16, {{.69, .2, 1, 0}, {.69, .79, 1, .26}, {.605, .87, .32, 1}});
    disk(b, rocker, m.shifted(0, 0, .87 * radius), .605 * radius, 16);
    b.detail = 0;
}

void toggle(Builder &b, Surface m, int direction) {
    b.detail = 8;
    turned(b, steel, m, .0062, 6,
           {{1, 0, 1, 0}, {1, .49, 1, 0}, {.89, .59, 0, 1}, {.33, .59, 0, 1}});
    V3 tip = m.at(0, .009 * direction, .018);
    b.rod(steel, m.c, tip, .00205, .00265, 8);
    b.detail = 1;
    Surface toggleCap(tip, m.r, unit(cross(tip - m.c, m.r)));
    turned(b, rocker, toggleCap, .0037, 8,
           {{.51, -1, 1, -1}, {1, -.28, 1, -.35}, {.95, .49, 1, .41}, {.42, 1, .33, 1}});
    disk(b, rocker, toggleCap.shifted(0, 0, .0037), .42 * .0037, 8);
    b.detail = 0;
}

void legend(Builder &b, Surface m, double x, double y, double height, std::string_view text) {
    cockpitLabel(b, m.at(x, y), m.r, m.u, height, text);
}

const Surface front({0, .553, 1.052}, orientation(0, rad(-18)));

void blindPanel(Builder &b) {
    b.detail = 0;
    for (int s : {-1, 1}) {
        for (auto p : {front.shifted(s * .075, .133), front.shifted(s * .136, -.052)}) {
            turned(b, dark, p, .008, 12,
                   {{1, 0, 1, 0}, {1, .4, 1, .21}, {.91, .56, .11, 1}, {.4, .56, 0, 1}});
            cockpitBolt(b, p.at(0, 0, .0045), p.n, .005);
        }
    }
    gauge(b, airspeed, front.shifted(-.099, .089), .042);
    gauge(b, horizonBall, front.shifted(0, .089), .044);
    gauge(b, variometer, front.shifted(.099, .089), .042);
    gauge(b, altimeter, front.shifted(-.097, -.004), .034);
    gauge(b, compassCard, front.shifted(0, -.011), .046);
    gauge(b, turnSlip, front.shifted(.096, -.001), .042);
    button(b, front.shifted(-.074, .039), .008, 1);
    legend(b, front, -.101, .039, .0046, "COMP");
    // Tapered shock-mounted blind flying panel with a pressed crown.
    b.detail = 32;
    sheet(b, texturePlate, front, 26, 18, .012, [&](double u, double v) {
        double x = 2 * u - 1;
        return front.at(std::lerp(.144, .159, v) * x, std::lerp(-.069, .162 - .034 * x * x, v));
    });
    b.detail = 0;
}

constexpr double rake = .50;

double lift(double x) {
    return rake * std::max(0., x - .040);
}

Surface console(int side) {
    return {{side * .155, .565, 1.052}, orientation(rad(side * 58.), rad(-11))};
}

void sidePanel(Builder &b, int side) {
    Surface m = console(side);
    auto at = [&](double x, double y, double h = 0.) {
        return m.shifted(x * side, y + lift(x), h);
    };
    for (int i = 0; i < 6; ++i) {
        double x = .011 + i * .059;
        cockpitBolt(b, at(x, -.071 - .18 * x).c, m.n);
    }
    for (int i = 0; i < 5; ++i) {
        double x = .064 + i * .061;
        cockpitBolt(b, at(x, .223 - .682 * x).c, m.n);
    }
    if (side < 0) {
        gauge(b, mach, at(.045, .054), .036);
        gauge(b, radioHeight, at(.046, -.024), .036);
        gauge(b, contactHeight, at(.123, -.029), .039);
        gauge(b, undercarriage, at(.232, -.014), .030);
        gauge(b, flapPosition, at(.288, -.072), .026);
        gauge(b, trimPosition, at(.208, -.085), .021);
        lamp(b, at(.233, -.06), .008, 1);
        legend(b, at(.251, -.060), 0, 0, .0048, "HOOK");
        for (int i : {0, 1}) {
            button(b, at(.237, .060 - i * .025), .010, i ? 2 : 1);
            legend(b, at(.214, .060 - i * .025), 0, 0, .005, i ? "DOWN" : "UP");
        }
        b.detail = 36;
        sheet(b, texturePlate, m, 9, 10, .004, [&](double u, double v) {
            return at(.14 + side * .05 * (2 * u - 1), .063 + .049 * (2 * v - 1), .002).c;
        });
        b.detail = 0;
        for (int i : {-1, 1}) {
            for (int j : {-1, 1}) {
                cockpitBolt(b, at(.14 + i * .045, .063 + j * .044, .002).c, m.n, .0025);
            }
        }
        Surface card = at(.048, .129, .0015);
        rounded(b, texturePlate, card, .023, .025, .002, .0016);
        for (int j = 0; j < 4; ++j) {
            constexpr std::string_view data[] = {"R.P.M.", "7800", "J.P.T.", "530 C"};
            legend(b, card, 0, .0165 - j * .0105, .0056, data[j]);
        }
    } else {
        gauge(b, engineSpeed, at(.047, .132), .039);
        gauge(b, jetTemperature, at(.134, .105), .037);
        gauge(b, torque, at(.033, .054), .029);
        gauge(b, fuelPressure, at(.097, .034), .029);
        gauge(b, oilTemperature, at(.163, .020), .029);
        gauge(b, oilPressure, at(.089, -.035), .029);
        gauge(b, fuelBody, at(.152, -.048), .029);
        gauge(b, fuelInner, at(.217, -.058), .029);
        gauge(b, fuelOuter, at(.281, -.07), .029);
        lamp(b, at(.058, .006), .008, 0);
        legend(b, at(.031, .011), 0, 0, .0046, "REVERSE");
        legend(b, at(.031, .004), 0, 0, .0046, "TORQUE");
        for (int i : {0, 1}) {
            Surface centre = at(.216, .042 - i * .044);
            lamp(b, centre, .009, 0);
            legend(b, centre, 0, -.015, .0046, i ? "PIPE" : "FIRE");
            button(b, at(.252, .024 - i * .042), .012, 4);
        }
        knob(b, at(.028, -.033), .013);
        legend(b, at(.15, -.085), 0, 0, .0046, "FUSELAGE");
        legend(b, at(.215, -.097), 0, 0, .0046, "INNER WING");
        legend(b, at(.28, -.109), 0, 0, .0046, "OUTER WING");
    }
    b.detail = 35;
    sheet(b, panel, m, 24, 17, .008, [&](double u, double v) {
        double s = side > 0 ? u : 1. - u;
        double x = .316 * s;
        double top = .194 - .17 * std::max(0., (x - .071) / .248);
        return at(x, std::lerp(-.078 - .059 * s, top, v)).c;
    });
    b.detail = 0;
}

// A removable flight computer on the port access cover. Keep the two
// pivots, panel and the actual emissive surface in the aircraft mesh so
// every camera, the depth pass and the cockpit shadow see the same unit.
void chartMount(Builder &b) {
    auto base = console(-1).shifted(-.14, .063 + lift(.14), .002);
    const Surface face(chartCentre, orientation(rad(-23), rad(-26)));
    V3 joint = base.at(0, 0, .027);
    V3 socket = face.at(0, 0, -.031);
    rounded(b, instrument, base.shifted(0, 0, .006), .029, .028, .006, .006);
    for (double s : {-1., 1.}) {
        cockpitBolt(b, base.at(s * .021, s * .020, .006), base.n);
    }
    b.rod(steel, base.c, joint, .009);
    b.rod(rocker, joint, socket, .012);
    for (auto centre : {joint, socket}) {
        Surface hinge(centre, north, zenith);
        turned(b, instrument, hinge, .016, 16,
               {{.87, -.69, 1, -.4},
                {1, -.53, 1, 0},
                {1, .53, 1, 0},
                {.87, .69, .4, 1},
                {.28, .69, 0, 1}});
        cockpitBolt(b, hinge.at(0, 0, .011), hinge.n, .005);
        disk(b, instrument, {hinge.at(0, 0, -.01104), -north, zenith}, .01392, 16);
    }
    b.rod(steel, socket, face.c - face.n * .014, .01);
    auto cable = curve<12>([&](double u) {
        V3 a = face.at(.027, -.056, -.017), c = base.at(.023, -.015, .003);
        return (a + (c - a) * u) - (zenith * .028 + east * .012) * (4 * u * (1 - u));
    });
    b.sweep(dark, cable, east, .002, .002, 8);

    // Rubber overmould, thin metal rim and recessed glass. The rear cover
    // faces away from the pilot and remains visible through the canopy.
    auto housing = face.shifted(0, -.002, 0);
    rounded(b, dark, {housing.at(0, 0, -.018), -face.r, face.u}, .049, .066, .006, .007);
    rounded(b, instrument, housing.shifted(0, 0, -.0015), .0515, .068, .011, .008);
    rounded(b, steel, housing.shifted(0, 0, -.0008), .0505, .067, .0009, .007);
    rounded(b, dark, housing, .050, .0665, .001, .007);
    rounded(b, instrument, face.shifted(0, 0, .0003), .0446, .0590, .0004, .002);
    for (double s : {-1., 1.}) {
        for (double t : {-1., 1.}) {
            cockpitBolt(b, housing.at(s * .045, t * .061, 0), face.n, .00165);
        }
    }
    legend(b, face, 0, -.0633, .0035, "EXPLORA");
    for (int i = 0; i < 5; ++i) {
        rounded(b, rocker, face.shifted(.034 + .0018 * i, -.063, .0005), .00045, .0017, .0006,
                .0004);
    }
    b.chartBegin = b.indices.size();
    b.patch(instrument, 1, 1, [&](double u, double v) {
        return face.at((u - .5) * .0864, (v - .5) * .1152, .00052);
    });
}

void lowerPanel(Builder &b, int side) {
    Surface upper = console(side);
    Surface m(upper.at(side * .165, -.129 + lift(.165)),
              orientation(rad(side * 58.), rad(-28), -side * std::atan(rake)));
    Surface p = m.shifted(0, -.016);
    for (int i : {-1, 1}) {
        for (int j : {-1, 1}) {
            cockpitBolt(b, p.at(i * .132, j * .039), m.n);
        }
    }
    if (side > 0) {
        gauge(b, pneumatic, p.shifted(-.005, 0), .029);
        gauge(b, oxygen, p.shifted(.101, -.010), .025);
        knob(b, p.shifted(.048, -.003), .013);
        button(b, p.shifted(-.052, .007), .009, 1);
        legend(b, p, -.052, -.012, .004, "FUEL");
        legend(b, p, .046, -.026, .004, "VENT");
    } else {
        Surface switches = p.shifted(0, -.016);
        toggle(b, switches.shifted(-.065, .003), 1);
        lamp(b, switches.shifted(-.024, .003), .008, 0);
        toggle(b, switches.shifted(.017, .003), -1);
        button(b, switches.shifted(.061, .003), .011, 1);
        legend(b, switches, -.065, .021, .005, "IGNITION");
        legend(b, switches, .017, .021, .005, "CARTRIDGE");
        legend(b, switches, .061, .021, .005, "START");
        legend(b, switches, -.065, -.016, .005, "OFF");
        legend(b, switches, .017, -.016, .005, "TWO");
    }
    b.detail = 35;
    sheet(b, panel, p, 19, 7, .021,
          [&](double u, double v) { return p.at(.141 * (2 * u - 1), .047 * (2 * v - 1)); });
    b.detail = 0;
}

// Two pairs of red floods and one pair of UV lamps. The lens of each
// fixture is also the origin of the corresponding irradiance calculation.
void flood(Builder &b, V3 lens, V3 aim, V3 foot, bool uv) {
    V3 axis = unit(aim - lens), right = unit(cross(zenith, axis));
    Surface m(lens, right, cross(axis, right));
    double r = uv ? .012 : .011;
    V3 socket = lens - axis * (r * 2.15);
    b.detail = 1;
    b.rod(rocker, foot, socket, .0045, .004, 8);
    turned(b, instrument, m, r, 12,
           {{.57, -2.36, .3, -1},
            {.83, -2.18, 1, -.28},
            {.88, -.39, 1, -.2},
            {1, -.29, 1, 0},
            {.99, .09, .8, .36},
            {.79, .115, -.88, .5},
            {.76, 0, -1, .1}});
    disk(b, instrument, {m.at(0, 0, -2.36 * r), m.r, -m.u}, r * .57, 12);
    b.detail = uv ? 12 : 11;
    disk(b, light, m, .76 * r, 12);
    b.detail = 0;
}

void floods(Builder &b) {
    for (double s : {-1., 1.}) {
        flood(b, {WYVERN_BROW(s)}, {WYVERN_BROW_TARGET(s)}, {s * .145, .556, 1.336}, false);
        flood(b, {WYVERN_SHELF(s)}, {WYVERN_SHELF_TARGET(s)}, {s * .365, .050, 1.103}, false);
        double t = .5 + s * .247;
        V3 radial = unit(cross(arch(t + .001) - arch(t - .001), north));
        V3 support = arch(t) - radial * .012;
        flood(b, {WYVERN_ARCH(s)}, {WYVERN_ARCH_TARGET(s)}, support, true);
    }
}

void coaming(Builder &b) {
    // Bridge the space behind the instruments to the windscreen sill
    // with an arched glare shield. Its skins share the same top curve.
    auto edge = [](double t) {
        double s = 2 * t - 1;
        return V3{.317 * s, .625 - .102 * s * s, 1.34 - .275 * s * s};
    };
    auto rim = [](double t) {
        double s = 2 * t - 1;
        V3 p = railPoint(1.30 - .775 * std::abs(s));
        return V3{std::copysign(p.x, s), p.y, p.z - .009};
    };
    b.patch(panel, 32, 13, [&](double u, double v) {
        V3 p = edge(u);
        return V3{p.x, std::lerp(.568, p.y + .052, v), std::lerp(.932, p.z - .014, v)};
    });
    b.patch(panel, 32, 1, [&](double u, double v) {
        return edge(u) + (north * .052 - zenith * .014) * (1. - v);
    });
    b.patch(panel, 32, 9, [&](double u, double v) {
        V3 a = edge(u), c = rim(u);
        return a * (1 - v) + c * v;
    });
    b.sweep(leather, curve<40>(edge), north, .012, .017, 10, true);
    for (int s : {-1, 1}) {
        Surface m({s * .146, .541, 1.280}, orientation(rad(s * 10.), rad(-15)));
        rounded(b, panel, m, .024, .069, .061, .011);
        for (int k : {-1, 1}) {
            cockpitBolt(b, m.at(-s * .015, k * .057), m.n, .003);
        }
        if (s < 0) {
            lamp(b, m.shifted(.002, .042), .010, 6);
            lamp(b, m.shifted(.002, .006), .010, 7);
            lamp(b, m.shifted(.002, -.03), .010, 8);
        } else {
            lamp(b, m.shifted(0, .043), .010, 9);
            lamp(b, m.shifted(0, -.03), .010, 10);
            legend(b, m, 0, -.011, .0056, "POWER");
        }
    }
}

void backupCompass(Builder &b) {
    Surface m({.183, .319, 1.568}, unit(V3{.489, -.183, 0}), zenith);
    b.rod(instrument, m.c - zenith * .025, m.c + zenith * .021, .022, .022, 24);
    Surface cap(m.c + zenith * .021, m.r, -m.n);
    // Trim caps and two captive fasteners on the shelf-mounted E2a.
    disk(b, instrument, cap, .022, 24);
    b.rod(instrument, cap.c, cap.c + zenith * .004, .022, .019, 24);
    disk(b, instrument, cap.shifted(0, 0, .004), .019, 24);
    Surface window = m.shifted(0, 0, .0225);
    rounded(b, instrument, window, .019, .012, .012, .004);
    b.detail = standby;
    b.patch(dial, 1, 1,
            [&](double u, double v) { return window.at((u - .5) * .032, (v - .5) * .017, .0004); });
    b.detail = 0;
    for (int i : {-1, 1}) {
        cockpitBolt(b, window.at(i * .0165, .0095), window.n, .0015);
    }
}
} // namespace

void cockpitInstrument(Builder &b, Face face, V3 centre, V3 right, V3 up, double radius) {
    float save = b.detail;
    gauge(b, face, {centre, right, up}, radius);
    b.detail = save;
}

void Builder::cockpit() {
    part = detail = 0;
    occlusion = 1;
    sights(*this);
    controls(*this);
    backupCompass(*this);
    floods(*this);
    blindPanel(*this);
    for (int side : {-1, 1}) {
        sidePanel(*this, side);
        lowerPanel(*this, side);
    }
    coaming(*this);
    seatInterior(*this);
    cockpitframe(*this);
    part = detail = 0;
    occlusion = 1;
    chartMount(*this);
}

void Builder::cockpitGlass() {
    sightsGlass(*this);
}
} // namespace fly::wyvern
