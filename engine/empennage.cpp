#include "empennage.hpp"
#include "hinges.hpp"

namespace fly::wyvern {
namespace {
// Close an exposed end of an indexed rod or sweep. Only the normal is
// discontinuous at the rim. Reuse its exact positions to avoid tiny gaps.
void cap(Builder &b, uint32_t ring, int sides, V3 outward) {
    uint32_t start = b.vertices.size();
    V3 p = b.vertices[ring].point.xyz();
    V3 n = cross(b.vertices[ring + 1].point.xyz() - p, b.vertices[ring + 2].point.xyz() - p);
    bool reverse = dot(n, outward) < 0;
    for (int i = 0; i < sides; ++i) {
        Vertex v = b.vertices[ring + i];
        v.normal = pack(outward, v.normal.w);
        b.vertices.push_back(v);
        if (i > 1) {
            uint32_t end = start + i;
            b.indices.push_back(start);
            b.indices.push_back(end - 1 + reverse);
            b.indices.push_back(end - reverse);
        }
    }
}

void pin(Builder &b, Finish m, V3 a, V3 z, double r, double tip, int sides) {
    uint32_t ring = b.vertices.size();
    V3 axis = unit(z - a);
    b.rod(m, a, z, r, tip, sides);
    cap(b, ring, sides, -axis);
    cap(b, ring + sides + 1, sides, axis);
}

// A raised sheet and its bevelled seal. The entire sheet, including the
// bevel, is evaluated in the parent surface chart. Positive h is outwards.
template <class F>
void sheet(Builder &b, int nu, int nv, F point, double h, double du, double dv, bool reverse) {
    // Keep the gasket nearly flush on the thin trailing edge. A deep,
    // steep bevel hides the seal itself when seen along the airfoil.
    const double inset = h * -.25;
    b.patch(paint, nu, nv, [&](double u, double v) { return point(u, v, h); }, reverse);
    for (int i : {0, 1}) {
        double d = 2 * i - 1;
        b.patch(
            dark, nv, 1,
            [&](double v, double t) {
                return point(i + d * du * t, v + (2 * v - 1) * dv * t, std::lerp(h, inset, t));
            },
            reverse != (i == 1));
        b.patch(
            dark, nu, 1,
            [&](double u, double t) {
                return point(u + (2 * u - 1) * du * t, i + d * dv * t, std::lerp(h, inset, t));
            },
            reverse != (i == 0));
    }
}

// Offset from the actual fuselage ellipse, along its section normal.
V3 belly(V3 d, double y, double s, double c, double h) {
    double r = .5 * (d.z - d.y);
    return V3{d.x * s, y, d.y + r * (1 - c)} + unit({r * s, 0, -d.x * c}) * h;
}

void doors(Builder &b) {
    // The tailwheel retracts forward. Each leaf curves up round the body,
    // narrowing toward the stern with the same cross sections as the hull.
    b.detail = 0;
    for (double side : {-1., 1.}) {
        auto point = [&](double u, double v, double h) {
            double y = std::lerp(-4.293, -5.440, v);
            double a = side * std::lerp(.014, .63, u);
            return belly(hullSection(y), y, std::sin(a), std::cos(a), h);
        };
        sheet(b, 6, 5, point, .0035, .023, .0068, side < 0);
        b.detail = 3;
        for (double v : {.118, .872}) {
            V3 a = point(1.008, v - .029, 0), c = point(1.008, v + .029, 0);
            pin(b, paint, a, c, .008, .008, 6);
        }
        b.detail = 0;
    }
}

void hook(Builder &b) {
    // The stowed shaft sits within a shallow channel just aft of the doors.
    constexpr double base = -5.503, throat = -6.884;
    b.occlusion = .57;
    b.patch(dark, 6, 12, [](double u, double v) {
        // Adapt station spacing to the narrowing stern. Keep a fixed
        // physical half-width w on every section, even as the sidewalls
        // steepen. Solve |ellipse(a) - ellipse(0)| = |w| for k=1-cos(a).
        double y = std::lerp(base + .042, throat, v * (1.57 - .57 * v));
        V3 d = hullSection(y);
        double w = (2 * u - 1) * .046, x2 = d.x * d.x, r = .5 * (d.z - d.y);
        double k = w * w / (x2 + std::sqrt(x2 * x2 + (r * r - x2) * w * w));
        return belly(d, y, std::copysign(std::sqrt(k * (2 - k)), w), 1 - k, .0024);
    });
    b.occlusion = 1;
    auto axis = [](double y) { return V3{0, y, hullSection(y).y - .016}; };
    b.detail = 0;
    b.sweep(paint, curve<8>([&](double t) { return axis(std::lerp(base, throat, t)); }), zenith,
            .041, .035, 8, true);
    V3 pivot = axis(base);
    b.detail = 3;
    pin(b, paint, pivot - east * .055, pivot + east * .055, .043, .043, 10);
    for (double s : {-1., 1.}) {
        uint32_t start = b.vertices.size();
        b.rod(steel, pivot + east * (s * .054), pivot + east * (s * .064), .021, .018, 6);
        cap(b, start + 7, 6, east * s);
    }
    // A forged, tapering return on the end of the shaft. Its planar arc
    // gives the transverse frame directly, with no accumulated twist.
    constexpr double radius = .074, a = -.53, end = 3.41;
    auto inside = [](double t) { return V3{0, std::sin(t), -std::cos(t)}; };
    V3 centre = axis(throat) + inside(a) * radius;
    uint32_t start = b.vertices.size();
    b.patch(
        paint, 10, 16,
        [&](double u, double v) {
            double t = std::lerp(a, end, v), phi = 2 * pi * u;
            double scale = 1. - .56 * v * v;
            return centre + inside(t) * (.038 * std::cos(phi) * scale - radius) +
                   east * (.045 * std::sin(phi) * scale);
        },
        false, true);
    cap(b, start + 11 * 16, 10, {0, -std::cos(end), -std::sin(end)});
    // Forged shoulder. Its closed ends overlap both the darker bill and
    // the enamelled shank, whose cross sections differ at the joint.
    V3 tangent{0, -std::cos(a), -std::sin(a)};
    pin(b, paint, axis(throat) - tangent * .048, axis(throat) + tangent * .013, .053, .048, 10);
}

// Use the original section ordinates on both faces. The chart coordinates
// are span and longitudinal station for an elevator, height and station for
// the rudder. Increasing station parameter on a panel points aft.
struct Control {
    double side; // port −1, starboard +1, rudder 0

    V3 section(double s) const { return side == 0 ? verticalTail(s) : horizontalTail(s); }

    bool reverse(double face) const { return side == 0 ? face < 0 : face * side > 0; }

    float enamel(double face) const { return side != 0 && face > 0 ? 1.f : 0.f; }

    double tabFront(double s) const { return side == 0 ? -6.84 + .078 * (s - 1.) : -6.884; }

    const Hinge &line() const { return side == 0 ? rudder : elevator; }

    V3 pivot(double s) const {
        return side == 0 ? V3{0, rudder.position(s), s}
                         : V3{side * s, elevator.position(s), elevator.height(s)};
    }

    V3 skin(double s, double y, double face, double h = 0.) const {
        V3 d = section(s);
        double c = d.x - d.y, t = (d.x - y) / c;
        if (side == 0) {
            return {face * (c * halfThickness(t, d.z) + h), y, s};
        }
        return {side * s, y,
                d.z + c * (.3 - t) * std::tan(rad(-.8)) + face * (c * halfThickness(t, .098) + h)};
    }

    // Narrow covers and raised eyes for the short link crossing the tab
    // joint. Roll the edges below the skin to close each fitting.
    void fitting(Builder &b, double s, double y, double face, double span, double chord,
                 double height) const {
        b.patch(
            paint, 4, 4,
            [&](double u, double v) {
                double x = 2 * u - 1, z = 2 * v - 1;
                return skin(s + span * x, y - chord * z, face,
                            height * (1. - x * x) * (1. - z * z) - .0008);
            },
            reverse(face));
    }

    void tab(Builder &b) const {
        // Port spring tab, starboard trim tab, and rudder trim tab.
        // The neutral tabs share the parent control's rigid transform.
        b.part = side == 0 ? 14 : side < 0 ? 12 : 13;
        double lo = side == 0 ? .784 : .338, hi = side == 0 ? 1.377 : 1.445;
        for (double face : {-1., 1.}) {
            b.detail = enamel(face);
            sheet(
                b, 4, 1,
                [&](double u, double v, double h) {
                    double s = std::lerp(lo, hi, u);
                    // Set the hinge and trailing seal widths in metres.
                    // Fractions of the tapering tab chord make the seal
                    // disappear at the outboard end.
                    double t = std::clamp(v, 0., 1.);
                    double y = std::lerp(tabFront(s), section(s).y + .006, t) +
                               (t - v) * (v < 0 ? .008 : .004);
                    return skin(s, y, face, h);
                },
                .0015, .0065 / (hi - lo), 1., reverse(face));
        }
        double s = side == 0 ? .896 : .536;
        double y = tabFront(s), face = side == 0 ? -1. : 1.;
        b.detail = enamel(face);
        fitting(b, s, y + .076, face, .019, .064, .019);
        fitting(b, s, y - .037, face, .014, .026, .018);
        b.rod(steel, skin(s, y + .076, face, .013), skin(s, y - .037, face, .012), .0042, .0042, 6);
    }

    void bearing(Builder &b, double s) const {
        // The straight rotation axis and the local section centre can be
        // millimetres apart. Use the same axis as vertex motion, including
        // the elevator rise, then fit the axle to the thinner side.
        b.part = 0;
        auto room = [&](double face) {
            return fly::length(skin(s, line().position(s), face) - pivot(s));
        };
        double r = std::min(.012, .39 * std::min(room(-1), room(1)));
        pin(b, steel, pivot(s - .041), pivot(s + .041), r, r, 6);
        for (double face : {-1., 1.}) {
            b.detail = enamel(face);
            b.patch(
                paint, 2, 3,
                [&](double u, double v) {
                    double x = 2 * u - 1, q = 2 * v - 1, span = s + .027 * x;
                    return skin(span, line().position(span) + .061 - .050 * q, face,
                                .008 * (1. - x * x) * (1. - q * q) - .001);
                },
                reverse(face));
        }
    }

    void roots(Builder &b) const {
        b.part = 0;
        for (double face : {-1., 1.}) {
            b.detail = enamel(face);
            // Fair the spar root between two curved surfaces. Solve the
            // transverse contact station on each section and tuck the two
            // attachments just inside their respective parent skins.
            b.patch(
                paint, 4, 7,
                [&](double u, double v) {
                    double y = std::lerp(-5.116, -6.390, v);
                    double edge = .068 * (1. - std::cos(u * pi * .5)) - .0025;
                    double rise = .069 * (1. - std::sin(u * pi * .5)) * 4 * v * (1. - v) - .0025;
                    double s = halfHull(y, .17) + edge;
                    for (int i = 0; i < 2; ++i) {
                        s = halfHull(y, skin(s, y, face, rise).z) + edge;
                    }
                    return skin(s, y, face, rise);
                },
                reverse(face));
            // A shallow reinforcing saddle surrounds the
            // inclined auxiliary fin on both faces of the cantilever.
            b.patch(
                paint, 4, 5,
                [&](double u, double v) {
                    double y = std::lerp(-5.727, -6.385, v), q = 2 * u - 1;
                    double centre = 2.18 - .17 * (skin(2.18, y, face).z - .52);
                    return skin(centre + .056 * q, y, face,
                                .034 * (1. - q * q) * 4 * v * (1. - v) - .002);
                },
                reverse(face));
        }
    }
};
} // namespace

void empennage(Builder &b) {
    float part = b.part, detail = b.detail, occlusion = b.occlusion;
    b.part = 0;
    b.occlusion = 1;
    doors(b);
    hook(b);
    for (double side : {-1., 1., 0.}) {
        Control c{side};
        c.tab(b);
        if (side == 0) {
            for (double s : {.875, 1.635, 2.426}) {
                c.bearing(b, s);
            }
        } else {
            for (double s : {.389, 1.485, 2.632}) {
                c.bearing(b, s);
            }
            c.roots(b);
        }
    }
    b.part = part;
    b.detail = detail;
    b.occlusion = occlusion;
}
} // namespace fly::wyvern
