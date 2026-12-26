#include "cooling.hpp"
#include "foil.hpp"

namespace fly::wyvern {
namespace {
// Closed rings share the first vertex. Emit small longitudinal strips so
// adjacent rings stay local even when a ring runs to 64 samples.
void strips(Builder &b, uint32_t base, int around, int along, bool reverse = false) {
    for (int i = 0; i < around; ++i) {
        uint32_t first = base + i, next = base + ((i + 1) % around);
        for (int j = 0; j < along; ++j, first += around, next += around) {
            uint32_t a = first, c = first + around, d = next, e = next + around;
            if (reverse) {
                std::swap(d, c);
            }
            for (uint32_t k : {a, d, e, a, e, c}) {
                b.indices.push_back(k);
            }
        }
    }
}

V3 radial(double angle) {
    return {std::sin(angle), 0, std::cos(angle)};
}

// Meridional stations (axial distance, radius). The cut-back Python cowl
// exposes a detachable gearbox cover. Air runs aft around the engine to
// a screen before turning back into the compressor. NACA RM E50K24,
// pp. 2–3, gives the nominal screen station for a test installation.
constexpr double screen = rearRotor - 5 * foot;
constexpr double droop = .016;

constexpr double coverRadius(double y) {
    return std::lerp(.500, .483, (y - 4.190) / (4.510 - 4.190));
}

constexpr V3 profile[]{{4.059, .636},
                       {4.060, .622},
                       {4.057, .608},
                       {4.046, .595},
                       {4.022, .585},
                       {3.982, .579},
                       {3.914, .579},
                       {3.776, .593},
                       {screen, .659},
                       {screen, .566},
                       {3.776, .528},
                       {3.914, .516},
                       {3.998, std::lerp(.516, .508, (3.998 - 3.914) / (4.047 - 3.914))},
                       {4.047, .508},
                       {4.190, .500},
                       {4.510, .483},
                       {4.528, .477},
                       {4.531, .467},
                       {4.540, .467},
                       // The following spinner stations are used for visibility only.
                       {4.540, .486},
                       {4.974, .437},
                       {4.991, .437},
                       {5.260, .407},
                       {5.525, .313},
                       {nose, 0.}};
constexpr int lip = 0, throat = 6, screenOuter = 8, screenInner = 9, neck = 11, shoulder = 16,
              seal = 18;

// A horizon integral in object space, shared by a full ring. At each
// azimuth the outer wall and the gearbox bound the transverse/forward
// slope of escaping rays. Enlarge the opening by the shaft eccentricity
// to leave room for the aircraft's full visibility bake.
float slotVisibility(int k, V3 t) {
    if (k == lip || k > neck + 1) {
        return 1;
    }
    V3 p = profile[k];
    double sum = 0;
    constexpr int slices = 24;
    for (int i = 0; i < slices; i++) {
        double c = std::cos(pi * (i + .5) / slices);
        double shift = -p.y * c, miss = p.y * p.y * (1 - c * c);
        double lo = 0., hi = 1e7;
        for (int j = lip; j <= screenOuter; j++) {
            double dy = profile[j].x - p.x;
            if (dy <= 0.) {
                continue;
            }
            double radius = profile[j].y + (k >= screenInner ? droop : 0.);
            double root = std::sqrt(std::max(0., radius * radius - miss));
            lo = std::max(lo, (shift - root) / dy);
            hi = std::min(hi, (shift + root) / dy);
        }
        if (c < 0.) {
            for (int j = screenInner; j < int(std::size(profile)); j++) {
                double dy = profile[j].x - p.x;
                double radius = profile[j].y - (k <= screenOuter ? droop : 0.);
                if (dy > 0. && radius > 0 && radius * radius > miss) {
                    hi = std::min(hi, (shift - std::sqrt(radius * radius - miss)) / dy);
                }
            }
        }
        // Integrate max(0,a*cos(theta)+b*sin(theta))*sin(theta)
        // between the two horizons. Slope u equals tan(theta).
        double a = -t.y, b = t.x * c;
        if (b < 0) {
            hi = std::min(hi, -a / b);
        }
        if (b > 0) {
            lo = std::max(lo, -a / b);
        }
        auto integral = [&](double u) { return b * std::atan(u) + (a * u - b) * u / (1 + u * u); };
        if (hi > lo) {
            sum += integral(hi) - integral(lo);
        }
    }
    return float(std::clamp(sum / slices, 0., 1.));
}

void inlet(Builder &b) {
    constexpr int n = 64;
    std::array<V3, n> rays;
    for (int i = 0; i < n; ++i) {
        rays[i] = radial((2 * pi / n) * i);
    }
    // Match the exact end tangent of the outside loft, which is not
    // rotationally symmetric despite ending at a circular section.
    constexpr double h = .000001;
    V3 slope = (hullSection(profile[lip].x) - hullSection(profile[lip].x - h)) / h;
    auto lathe = [&](int first, int last, Finish m) {
        uint32_t base = b.vertices.size();
        for (int j = first; j <= last; ++j) {
            V3 q = profile[j];
            V3 t = unit(profile[j + 1] - q);
            if (j == screenOuter || j == shoulder || j == seal) {
                t = unit(q - profile[j - 1]);
            } else if (j != lip && j != screenInner && j != shoulder + 1) {
                t = unit(t + unit(q - profile[j - 1]));
            }
            if (first == screenOuter) {
                t = -north;
            }
            V3 section = m == body ? hullSection(float(q.x)) : V3{};
            float ao = slotVisibility(j, t);
            for (V3 r : rays) {
                double offset = j <= screenOuter ? -droop : 0.;
                V3 p = r * q.y + north * q.x + zenith * offset;
                V3 normal = r * t.x - north * t.y;
                if (j == lip) {
                    double dz = .5 * (slope.z + slope.y + (slope.z - slope.y) * r.z);
                    normal = unit(r - north * (slope.x * r.x * r.x + dz * r.z));
                }
                F4 chart{};
                F4 pos = pack(p, m);
                if (m == body) {
                    chart.w = float((2 * pos.z - section.z - section.y) / (section.z - section.y));
                    chart.x = .68f * std::asin(std::clamp(chart.w, -1.f, 1.f));
                }
                b.vertices.push_back({pos, pack(normal, ao), chart});
            }
        }
        strips(b, base, n, last - first);
    };
    lathe(lip, throat, body);
    lathe(throat, screenOuter, rail);
    lathe(screenOuter, screenInner, dark);
    lathe(screenInner, neck, rail);
    lathe(neck, shoulder, hood);
    lathe(shoulder, seal, dark);

    // Behind each moving shell a radial return overlaps the fixed spindle.
    // Coincident cylinder radii alone would open cracks at arbitrary phase.
    auto backplate = [&](float part, double y, double radius, double shaft, int sides,
                         bool frontFace) {
        uint32_t base = b.vertices.size();
        for (double size : {radius, shaft * std::cos(pi / sides) - .001}) {
            for (V3 r : rays) {
                b.vertices.push_back({pack(r * size + north * y, dark),
                                      pack(frontFace ? north : -north, 1),
                                      {0, 0, part, 0}});
            }
        }
        strips(b, base, n, 1, !frontFace);
    };
    backplate(2, 4.540, .486, .467, 64, false);
    backplate(2, 4.974, .437, .432, 48, true);
    backplate(1, 4.991, .437, .428, 48, false);
}

// Lay a rolled D-section on the parent elliptical skin. Width here is
// angular distance along that section, lift is normal distance in metres.
// The inner return has its own wall, so the opening has real parallax.
struct Collar {
    double y, width, lift, height;
    double upperFlare = 0;
};

V3 skin(double side, double y, double a, double height) {
    auto h = hullSection(y);
    double r = .5 * (h.z - h.y);
    double c = side * std::cos(a), s = std::sin(a);
    V3 n = unit(V3{c / h.x, 0, s / r});
    return V3{c * h.x, y, .5 * (h.z + h.y) + r * s} + n * height;
}

template <int n>
void lid(Builder &b, V3 p, V3 normal, const std::array<V3, n> &loop, bool reverse) {
    uint32_t base = b.vertices.size();
    b.vertices.push_back({pack(p, dark), pack(normal, 1), {}});
    for (int i = 0; i < n; ++i) {
        b.vertices.push_back({pack(loop[i], dark), pack(normal, 1), {}});
        uint32_t prev = base + 1 + i, next = base + 1 + (i + 1) % n;
        if (reverse) {
            std::swap(prev, next);
        }
        for (uint32_t k : {base, prev, next}) {
            b.indices.push_back(k);
        }
    }
}

// Reduce the normal curvature of the inboard half to zero at its
// midline. This makes a D with a smooth tangent against the fuselage.
constexpr double innerShape(double widthFraction) {
    return 1 + .5 * widthFraction * widthFraction;
}

template <int n, auto surface = skin, size_t count>
void mouth(Builder &b, double side, double angle, const Collar (&rows)[count], Finish finish,
           int roll) {
    std::array<std::array<V3, n>, count> p;
    for (int i = 0; i < n; ++i) {
        V3 r = radial((2 * pi / n) * i);
        if (finish == wing && r.x < 0) {
            r.x *= innerShape(r.z);
        }
        for (size_t j = 0; j < count; ++j) {
            Collar h = rows[j];
            double width = h.width + h.upperFlare * std::max(0., r.z);
            p[j][i] = surface(side, h.y, angle + r.z * width, h.lift + r.x * h.height);
        }
    }
    auto shell = [&](int start, int end, Finish m) {
        uint32_t base = b.vertices.size();
        for (int j = start; j <= end; ++j) {
            for (int i = 0; i < n; ++i) {
                V3 tangent = p[j][(i + 1) % n] - p[j][(i + n - 1) % n];
                V3 along = unit(p[std::min(j + 1, int(count) - 1)][i] - p[j][i], {}) +
                           unit(p[j][i] - p[std::max(j - 1, 0)][i], {});
                V3 normal = unit(cross(tangent, along) * side);
                F4 chart{};
                if (m == wing) {
                    auto section = wingSection(p[j][i].x);
                    chart.x = float(rows[roll].y - rows[j].y);
                    chart.y = float(rows[j].y - section.trailing);
                    // Upper-surface paint wraps to the leading edge of
                    // each section, including where it rolls under the root.
                    chart.w = float(1. - (4. / n) * std::min(i, n - i));
                }
                b.vertices.push_back({pack(p[j][i], m), pack(normal, 1), chart});
            }
        }
        strips(b, base, n, end - start, side < 0);
    };
    shell(0, roll, finish);
    shell(roll, count - 1, rail);
    auto back = rows[count - 1];
    lid<n>(b, surface(side, back.y, angle, back.lift), north, p.back(), side < 0);
}

void inlets(Builder &b, double side) {
    // Foredeck ram scoops just outboard of the windscreen and the smaller
    // side intakes behind the removable engine panels.
    constexpr Collar upper[]{{.827, .030, -.014, .007}, {.9, .048, .001, .018},
                             {1.048, .065, .023, .032}, {1.092, .064, .027, .029},
                             {1.098, .057, .027, .025}, {1.092, .050, .027, .021},
                             {1.033, .048, .024, .019}};
    mouth<12>(b, side, rad(54), upper, rail, 4);
    constexpr Collar lateral[]{{2.197, .014, -.011, .005}, {2.28, .033, .007, .015},
                               {2.337, .044, .019, .026},  {2.378, .046, .020, .023},
                               {2.383, .040, .021, .018},  {2.374, .034, .021, .014},
                               {2.329, .032, .016, .013}};
    mouth<12>(b, side, rad(side < 0 ? 6.6 : -3.6), lateral, paint, 4);
    constexpr Collar lower[]{{2.097, .013, -.009, .004}, {2.162, .022, .006, .013},
                             {2.211, .031, .013, .017},  {2.225, .032, .017, .017},
                             {2.23, .028, .017, .013},   {2.223, .022, .017, .010},
                             {2.195, .021, .015, .009}};
    mouth<10>(b, side, rad(-22.5), lower, paint, 4);
}

// Narrow folded webs support the heat-exchanger face. The ends enter the
// liner. Only the leading turn and the two long faces are exposed.
void finWeb(Builder &b, double side, double angle, double fraction) {
    constexpr double y = 2.130;
    double span = .084 * std::sqrt(1 - fraction * fraction);
    V3 a = skin(side, y, angle, .093 - span * innerShape(fraction));
    V3 z = skin(side, y, angle, .093 + span);
    V3 h = unit(cross(z - a, north));
    uint32_t start = b.vertices.size();
    for (V3 p : {a, z}) {
        for (int i = 0; i < 4; i++) {
            double sign = i < 2 ? -1 : 1;
            bool fore = i == 1 || i == 2;
            V3 q = p + h * (.00165 * sign) - north * (fore ? 0 : .029);
            V3 normal = unit(h * sign + north * (fore ? 1 : 0));
            b.vertices.push_back({pack(q, paint), pack(normal, 1), {0, 0, 0, 3}});
        }
    }
    b.grid(start, 3, 1);
}

void cooler(Builder &b, double side) {
    // At the inboard end of the leading edge. The opening is swept into
    // the lower shoulder of the body, well ahead of the exposed wing.
    constexpr double angle = rad(-37.5);
    constexpr Collar wall[]{{.89, .100, .067, .071},         {1.19, .206, .102, .126, .045},
                            {1.47, .257, .134, .161, .073},  {1.76, .237, .121, .152, .065},
                            {2.108, .198, .099, .123, .046}, {2.35, .164, .079, .095, .014},
                            {2.435, .147, .074, .080},       {2.456, .136, .072, .070},
                            {2.458, .125, .072, .061},       {2.447, .118, .072, .055},
                            {2.405, .120, .076, .056},       {2.238, .142, .086, .071},
                            {2.064, .153, .097, .082}};
    mouth<24>(b, side, angle, wall, wing, 7);
    for (int k = -3; k <= 3; k++) {
        double t = k * .034;
        finWeb(b, side, angle + t, t / .15);
    }
}

// Pressed fasteners can follow the stationary fittings or either spinner.
void button(Builder &b, V3 p, V3 normal, double radius, Finish m, float part = 0) {
    V3 across = unit(cross(normal, north)), along = cross(normal, across);
    uint32_t base = b.vertices.size();
    b.vertices.push_back({pack(p + normal * .002, m), pack(normal, 1), {0, 0, part, 0}});
    for (int i = 0; i < 6; i++) {
        V3 d = radial(i * pi / 3.);
        V3 rim = across * d.z + along * d.x;
        V3 bevel = unit(normal + rim * .29);
        b.vertices.push_back(
            {pack(p + rim * radius - normal * .00095, m), pack(bevel, 1), {0, 0, part, 0}});
        for (uint32_t idx : {base, base + 1 + i, base + 1 + (i + 1) % 6}) {
            b.indices.push_back(idx);
        }
    }
}

// The electrically controlled outlet shutter has two positions. A warm
// Python in flight uses the open one. Wrap its shell over the underside
// of the intake, with a folded trailing lip and recessed linkage.
void shutter(Builder &b, double side) {
    auto plate = [&](double u, double t) {
        double x = .571 + .176 * u, d = x - .646;
        return V3{side * x, 1.76 - .535 * t, -.739 + 3.45 * d * d - .073 * t};
    };
    b.patch(paint, 4, 1, plate, side < 0);
    b.patch(
        paint, 4, 1, [&](double u, double v) { return plate(u, 1) + zenith * (.006 * v); },
        side < 0);
    b.detail = 3;
    b.patch(paint, 4, 1, [&](double u, double v) { return plate(u, v) + zenith * .006; }, side > 0);
    b.detail = 0;
    for (double edge : {0., 1.}) {
        b.patch(
            paint, 3, 2,
            [&](double u, double v) {
                V3 p = plate(edge, u);
                p.z = std::lerp(p.z, -.624, v);
                return p;
            },
            (edge > 0) == (side > 0));
    }
    b.patch(
        dark, 4, 1,
        [&](double u, double v) {
            V3 p = plate(u, .798);
            p.z = std::lerp(p.z, -.611, v);
            return p;
        },
        side < 0);
    for (double u : {.18, .82}) {
        V3 p = plate(u, .91);
        V3 n = unit(V3{side * 6.9 * (std::abs(p.x) - .646), .073 / .535, -1.});
        button(b, p, n, .008, steel);
    }
    V3 link = plate(.5, .91);
    b.rod(steel, link + zenith * .004, link + V3{0, .038, .193}, .0095, .013, 8);
}

void housing(Builder &b) {
    constexpr double angle = pi / 36;
    double aft = 4.567, slope = (.486 - .437) / (4.974 - 4.54);
    for (int i = 0; i < 8; i++) {
        V3 r = radial((i + .5) * pi * .25);
        button(b, r * (.486 - slope * (aft - 4.54)) + north * aft, unit(r + north * slope), .011,
               spinner, 2);
        V3 fore = r * (.437 * std::cos(angle)) + north * (4.991 + (nose - 4.991) * std::sin(angle));
        button(b, fore, unit(r + north * (.437 * std::tan(angle) / (nose - 4.991))), .011, spinner,
               1);
    }
}

// Fixed starter and inspection fittings are seated in the sloped fairing
// rather than attached to either spinning row.
V3 shell(double side, double y, double a, double height) {
    return V3{side * std::cos(a), 0, std::sin(a)} * (coverRadius(y) + height) + north * y;
}

template <int n> void socket(Builder &b, V3 p, V3 normal, double radius) {
    V3 across = unit(cross(normal, north)), along = cross(normal, across);
    std::array<V3, n> edge;
    uint32_t base = b.vertices.size();
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < n; i++) {
            V3 uv = radial(i * 2 * pi / n);
            V3 r = across * uv.z + along * uv.x;
            V3 s = p +
                   r * (radius + (j == 0   ? .006
                                  : j == 1 ? .003
                                           : 0)) +
                   normal * (j == 0   ? -.003
                             : j == 1 ? .006
                                      : .0014);
            V3 direction = unit(normal + r * (j == 0 ? 2. : j == 1 ? 0. : -1.6));
            b.vertices.push_back({pack(s, paint), pack(direction, 1), {0, 0, 0, 3}});
            if (j == 2) {
                edge[i] = s;
            }
        }
    }
    strips(b, base, n, 2);
    lid<n>(b, p + normal * .0007, normal, edge, false);
}

void access(Builder &b) {
    constexpr Collar vent[]{{4.252, .020, -.01, .003}, {4.322, .044, .001, .012},
                            {4.385, .062, .015, .022}, {4.422, .057, .018, .020},
                            {4.430, .053, .019, .016}, {4.423, .042, .019, .012},
                            {4.372, .038, .015, .011}};
    mouth<12, shell>(b, 1., rad(-16.), vent, paint, 4);
    // Upper starter-housing plugs on the port side.
    auto plug = [&](double y, double a, double r) {
        V3 p = shell(-1., y, a, 0);
        socket<10>(b, p, unit(V3{-std::cos(a), .053, std::sin(a)}), r);
    };
    plug(4.27, rad(14.5), .021);
    plug(4.154, rad(25.), .014);

    // The port service door follows the gearbox taper. Its upper hinge
    // leaves bridge the lip and carry short rolled knuckles.
    auto hatch = [&](double u, double v, double lift) {
        return shell(-1., std::lerp(4.115, 4.455, v), std::lerp(rad(-54.), rad(-12.), u), lift);
    };
    b.detail = 3;
    b.patch(paint, 8, 1, [&](double u, double v) { return hatch(u, v, .001); });
    b.detail = 0;
    b.patch(paint, 8, 2,
            [&](double u, double v) { return hatch(.007 + .986 * u, .008 + .984 * v, .0023); });
    for (double v : {.137, .863}) {
        b.patch(paint, 4, 1, [&](double u, double t) {
            return hatch(.858 + .247 * u, v + .024 * (2 * t - 1), .001 + .004 * std::sin(pi * u));
        });
        b.detail = 3;
        b.patch(paint, 6, 3, [&](double u, double t) {
            return hatch(.975 + .050 * u, v + .032 * (2 * t - 1),
                         .001 + .010 * std::sin(pi * u) * (4 * t * (1 - t)));
        });
        b.detail = 0;
        V3 stud = hatch(.91, v, .0035);
        button(b, stud, unit(V3{stud.x, .026, stud.z}), .006, steel);
        V3 p = hatch(.10, v, .0023);
        button(b, p, unit(V3{p.x, .026, p.z}), .011, steel);
    }
    V3 p = hatch(.46, .395, .0023);
    socket<8>(b, p, unit(V3{p.x, .026, p.z}), .017);

    // Circular opening appears on the starboard side above the wing.
    p = skin(1., 1.66, rad(10.), 0.);
    socket<16>(b, p, unit(skin(1., 1.66, rad(10.), 1) - p), .042);
}

} // namespace

void cooling(Builder &b) {
    float oldPart = b.part, oldDetail = b.detail, oldOcclusion = b.occlusion;
    b.part = b.detail = 0;
    b.occlusion = 1;
    inlet(b);
    housing(b);
    access(b);
    for (double side : {-1., 1.}) {
        inlets(b, side);
        cooler(b, side);
        shutter(b, side);
    }
    b.part = oldPart;
    b.detail = oldDetail;
    b.occlusion = oldOcclusion;
}
} // namespace fly::wyvern
