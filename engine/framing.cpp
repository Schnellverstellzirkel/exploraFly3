#include "framing.hpp"

namespace fly::wyvern {
namespace {
// Shared paint chart in wyvern.frag.
enum Layer { skyGrey, seaGrey, enamel, gunmetal, alloy, brass, scarlet, rescue, rubber };

void emit(Builder &b, V3 p, V3 n, Finish m = paint) {
    b.vertices.push_back({pack(p, m), pack(n, b.occlusion), {0, 0, b.part, b.detail}});
}

void face(Builder &b, uint32_t i, uint32_t j, uint32_t k, bool reverse = false) {
    b.indices.push_back(i);
    b.indices.push_back(reverse ? k : j);
    b.indices.push_back(reverse ? j : k);
}

template <size_t N> using Rim = std::array<V3, N>;

template <size_t N, class F> Rim<N> ring(F at) {
    Rim<N> path;
    for (size_t i = 0; i < N; ++i) {
        path[i] = at(i);
    }
    return path;
}

// Two closed edge loops. Share vertices along a rounded edge, split across
// folds so a highlight on one face cannot bleed onto the other.
template <size_t N>
void band(Builder &b, Layer coat, const Rim<N> &from, const Rim<N> &to, bool reverse = false) {
    auto base = uint32_t(b.vertices.size());
    b.detail = coat;
    for (size_t i = 0; i < N; ++i) {
        V3 across = reverse ? from[i] - to[i] : to[i] - from[i];
        for (auto loop : {&from, &to}) {
            V3 t = (*loop)[(i + 1) % N] - (*loop)[(i + N - 1) % N];
            emit(b, (*loop)[i], unit(cross(t, across)));
        }
        uint32_t a = base + 2 * i, c = base + 2 * ((i + 1) % N);
        face(b, a, c, c + 1, reverse);
        face(b, a, c + 1, a + 1, reverse);
    }
}

template <size_t N>
void cap(Builder &b, const Rim<N> &loop, V3 centre, V3 normal, Finish m = paint,
         bool reverse = false) {
    auto base = uint32_t(b.vertices.size());
    emit(b, centre, normal, m);
    for (size_t i = 0; i < N; ++i) {
        emit(b, loop[i], normal, m);
        face(b, base, base + i + 1, base + (i + 1) % N + 1, reverse);
    }
}

// Domed fastener with a buried skirt. No unseen shaft or back cap.
void button(Builder &b, V3 p, V3 n, double radius, Layer coat = gunmetal) {
    V3 r = unit(cross(n, std::abs(n.z) < .9 ? zenith : north));
    V3 u = cross(n, r);
    auto base = uint32_t(b.vertices.size());
    b.detail = coat;
    emit(b, p + n * (radius * .35), n);
    constexpr int sides = 7;
    for (int i = 0; i < sides; ++i) {
        double a = 2 * pi * i / sides;
        V3 d = r * std::cos(a) + u * std::sin(a);
        emit(b, p + (d - n * .07) * radius, unit(n + d * .8));
        face(b, base, base + i + 1, base + (i + 1) % sides + 1);
    }
}

// On the inward-facing bezel a head is large enough for a cut slot.
// The two half caps leave the dark supporting panel visible in the gap.
void screw(Builder &b, V3 p, V3 n, double radius) {
    V3 ref = unit(cross(n, std::abs(n.z) < .9 ? zenith : north));
    double phase = dot(p, {159, 401, 283});
    V3 r = ref * std::cos(phase) + cross(n, ref) * std::sin(phase);
    V3 u = cross(n, r);
    b.detail = alloy;
    for (double s : {-1., 1.}) {
        auto base = uint32_t(b.vertices.size());
        emit(b, p + (n * .31 + u * (.107 * s)) * radius, n);
        for (int i = 0; i <= 5; ++i) {
            double a = .107 + (pi - .214) * i / 5.;
            V3 d = (r * std::cos(a) + u * std::sin(a)) * s;
            emit(b, p + (d - n * .07) * radius, unit(n + d * .8));
            if (i) {
                face(b, base, base + i, base + i + 1);
            }
        }
    }
}

// The armoured light is one plane. Its compound-curved surround absorbs
// the offset to the arch, the two quarter lights and the sloping deck.
constexpr size_t arc = 16, sideSteps = 4, half = arc + sideSteps, count = 2 * half;
constexpr double rake = .665;

V3 pane(double x, double y) {
    return {x, y, 1.95 - rake * y};
}

V3 outward() {
    return unit({0, rake, 1});
}

Rim<count> opening() {
    return ring<count>([](size_t i) {
        bool top = i < half;
        size_t k = i % half;
        constexpr double w = .152;
        if (k <= arc) {
            double a = pi * (double(k) / arc - .5);
            return top ? pane(w * std::sin(a), .551 - .102 * std::cos(a))
                       : pane(-w * std::sin(a), .984 + .046 * std::cos(a));
        }
        double t = double(k - arc) / sideSteps;
        return top ? pane(w, std::lerp(.551, .984, t)) : pane(-w, std::lerp(.984, .551, t));
    });
}

V3 casing(Builder &b) {
    const auto lip = opening();
    const auto edge = ring<count>([](size_t i) {
        bool top = i < half;
        size_t k = i % half;
        if (k <= arc) {
            double u = 2. * k / arc - 1.;
            return top ? frontPane(u, 0) : frontPane(-u, 1);
        }
        double t = double(k - arc) / sideSteps;
        return top ? frontPane(1, t) : frontPane(-1, 1 - t);
    });
    V3 n = outward();
    auto rim = [&](double width, double relief) {
        return ring<count>([&](size_t i) {
            V3 tangent = lip[(i + 1) % count] - lip[(i + count - 1) % count];
            return lip[i] + unit(cross(tangent, n)) * width + n * relief;
        });
    };
    const auto exterior = rim(.018, .003), bead = rim(.011, .010), inside = rim(.010, -.030);
    band(b, seaGrey, edge, exterior);
    band(b, seaGrey, exterior, bead);
    band(b, rubber, bead, lip);
    band(b, rubber, lip, inside);
    band(b, enamel, edge, inside, true);

    // Seat both sets of fasteners in the actual coarse triangles. An
    // analytic offset on the unmeshed arc leaves floating heads at bends.
    for (auto seat : {&exterior, &inside}) {
        for (size_t i = 1; i < count; i += 2) {
            size_t j = (i + 1) % count;
            V3 a = edge[i], c = (*seat)[i], d = (*seat)[j];
            V3 normal = unit(cross(d - a, c - a));
            V3 centre = .32 * a + .36 * c + .32 * d;
            if (seat == &inside) {
                screw(b, centre, -normal, .0045);
            } else {
                button(b, centre, normal, .0045);
            }
        }
    }
    constexpr size_t pivot = half + arc / 2 - 1;
    return edge[pivot] * .30 + exterior[pivot] * .70;
}

// Parked wiper. Both rubber and its retaining channel share the glass
// plane. A pivot boss, the arm and a shorter rocking yoke carry the blade.
void wiper(Builder &b, V3 foot) {
    V3 n = outward();
    V3 blade = unit(pane(.133, .57) - pane(.127, .945));
    Axes axes{unit(cross(blade, n)), blade, n};
    V3 centre = pane(.130, .7575);
    b.detail = rubber;
    b.box(paint, centre + n * .002, {.0025, .226, .0024}, axes);
    b.detail = gunmetal;
    b.box(paint, centre + n * .0068, {.0048, .222, .0025}, axes);
    const auto arm = [&](V3 a, V3 c, double radius) {
        V3 along = unit(c - a);
        V3 right = unit(cross(along, n));
        b.box(paint, (a + c) * .5, {radius, .5 * fly::length(c - a), radius * .57},
              {right, along, cross(right, along)});
    };
    V3 hinge = centre + n * .021;
    for (double s : {-1., 1.}) {
        arm(hinge, centre + n * .009 + s * blade * .142, .0042);
    }
    V3 top = foot + n * .029;
    b.detail = enamel;
    b.rod(paint, foot - n * .010, top, .024, .015, 10);
    b.detail = gunmetal;
    arm(top, hinge, .006);
    button(b, hinge, n, .009, alloy);
    button(b, top, n, .015);
    // De-icing fluid nozzle on the fixed nose panel.
    V3 nozzle{0, 1.36, hullSection(1.36).z};
    b.detail = gunmetal;
    b.rod(paint, nozzle - zenith * .004, nozzle + zenith * .012, .015, .009, 8);
    button(b, nozzle + zenith * .012, zenith, .010);
    V3 tip = nozzle - north * .019 + zenith * .018;
    b.rod(steel, nozzle + zenith * .007, tip, .004, .003, 6);
    button(b, tip, unit(zenith - 2 * north), .003, rubber);
}

void clips(Builder &b) {
    for (double t : {.105, .202, .304, .696, .798, .895}) {
        V3 tangent = unit(arch(t + .001) - arch(t - .001));
        V3 radial = unit(cross(tangent, north));
        Axes local{tangent, cross(radial, tangent), radial};
        V3 p = arch(t) - radial * .016 - local.forward * .007;
        b.detail = gunmetal;
        b.box(paint, p, {.022, .017, .006}, local);
        for (double s : {-1., 1.}) {
            screw(b, p + tangent * (.012 * s) - radial * .006, -radial, .0041);
        }
    }
}

// Section radii of the metal tail of the sliding hood. End both skins
// at one tip each instead of pinching an entire vertex row to zero.
void fairing(Builder &b) {
    constexpr int n = 24, rows = 8;
    constexpr double tip = -1.58, step = (aftBow - tip) / rows;
    const auto sections = ring<rows + 1>([](size_t i) {
        double y = tip + i * step;
        auto p = railPoint(y);
        return V3{p.x, p.z, hoodPoint(.5, y).z - p.z};
    });
    const auto angles = ring<n + 1>([](size_t i) {
        double a = pi * (double(i) / n - .5);
        return V3{std::sin(a), 0, std::cos(a)};
    });
    for (bool inside : {false, true}) {
        b.detail = inside ? enamel : seaGrey;
        auto apex = uint32_t(b.vertices.size());
        double scale = inside ? .982 : 1.;
        double sign = inside ? -1. : 1.;
        V3 d = (sections[1] - sections[0]) / step;
        emit(b, {0, tip, sections[0].y}, sign * unit({0, -d.y - scale * d.z, 1}));
        for (int j = 1; j <= rows; ++j) {
            uint32_t base = uint32_t(b.vertices.size());
            int ahead = std::min(j + 1, rows);
            d = (sections[ahead] - sections[j - 1]) / ((ahead - j + 1) * step);
            V3 s = sections[j];
            for (int i = 0; i <= n; ++i) {
                V3 a = angles[i];
                V3 p{s.x * scale * a.x, tip + j * step, s.y + s.z * scale * a.z};
                V3 dt{s.x * a.z, 0, -s.z * a.x};
                V3 dy{d.x * scale * a.x, 1, d.y + d.z * scale * a.z};
                emit(b, p, sign * unit(cross(dt, dy)));
                if (i == 0) {
                    continue;
                }
                auto v = base + i;
                if (j == 1) {
                    face(b, apex, v, v - 1, inside);
                } else {
                    face(b, v - n - 2, v - n - 1, v, inside);
                    face(b, v - n - 2, v, v - 1, inside);
                }
            }
        }
    }

    // The aft hoop wraps over the glass. Its stiffener lies under the
    // fairing. Give the painted strip and inward-facing rib separate lips.
    auto rear = [](double t) { return hoodPoint(t, aftBow); };
    auto radial = [&](double t) { return unit(cross(rear(t + .0001) - rear(t - .0001), north)); };
    b.detail = skyGrey;
    b.sweep(paint, curve<32>(rear), north, .011, .022, 8, true);
    b.detail = enamel;
    b.sweep(paint, curve<24>([&](double t) { return rear(t) - radial(t) * .018 - north * .007; }),
            north, .013, .024, 8, true);
    for (int i = 1; i < 16; ++i) {
        double t = i / 16.;
        V3 nrm = radial(t);
        button(b, rear(t) + nrm * .0108, nrm, .0043);
    }
}

// The sliding moulding is straight in side elevation. Find its crossing
// with the elliptical hood and then with the fixed front arch.
double cutoff(double y) {
    double low = railPoint(y).z;
    return std::asin((hoodLip(y) - low) / (hoodPoint(.5, y).z - low)) / pi;
}

struct Sill {
    double start;
    V3 edge, delta, apex;

    Sill() {
        start = 1;
        for (int i = 0; i < 5; ++i) {
            start = 1 - cutoff(arch(start).y);
        }
        edge = arch(start);
        delta = edge - railPoint(edge.y);
        apex = frontPane(1, 1);
    }

    V3 quarter(double v) const {
        return railPoint(std::lerp(edge.y, apex.y, v)) + delta * ((1 - v) * (1 - v));
    }

    V3 at(double y) const {
        if (y > edge.y) {
            return quarter((y - edge.y) / (apex.y - edge.y));
        }
        return hoodPoint(1 - cutoff(y), y);
    }
};

// Width of the solid skirt above the cut in the elliptical fuselage.
double shellWidth(double y, double z, const Sill &sill) {
    V3 base = railPoint(y);
    if (z <= base.z) {
        return halfHull(y, z);
    }
    if (y < aftBow) {
        double d = (z - base.z) / (hoodPoint(.5, y).z - base.z);
        return base.x * std::sqrt(1 - d * d);
    }
    V3 lip = sill.at(y);
    return std::lerp(base.x, lip.x, (z - base.z) / (lip.z - base.z));
}

void track(Builder &b, double side) {
    // The hood follows the varying section. Its lower shoes bridge to a
    // straight guide, whose feet follow the actual fuselage flank.
    const Sill sill;
    auto base = [=](double y) {
        V3 p = sill.at(y);
        p.x *= side;
        return p;
    };
    constexpr double rear = -1.14, front = .342, slope = -.018, line = .401;
    V3 out = east * side;
    auto guide = [=](double y) { return V3{line * side, y, 1.134 + slope * y}; };
    for (bool inside : {false, true}) {
        b.detail = inside ? enamel : seaGrey;
        b.patch(
            paint, 16, 1,
            [&](double u, double v) {
                double y = std::lerp(aftBow, sill.apex.y - .026, u);
                V3 bottom = railPoint(y), top = sill.at(y);
                V3 p = bottom + (top - bottom) * v;
                p.x = side * (p.x - (inside ? .008 : 0.));
                return p;
            },
            inside != (side < 0));
    }
    // Seat the inward-facing studs on the same station edges as the
    // trimmed skin. Each head remains proud of the cable run.
    for (double i : {4., 7., 9., 10.}) {
        double y = std::lerp(aftBow, sill.apex.y - .026, i / 16.);
        V3 bottom = railPoint(y), top = sill.at(y);
        V3 p = bottom + (top - bottom) * .85;
        p.x = side * (p.x - .008);
        button(b, p, unit(-out + zenith * ((top.x - bottom.x) / (top.z - bottom.z))), .0041, alloy);
    }
    b.detail = seaGrey;
    b.sweep(paint, curve<7>([&](double t) {
                auto p = sill.quarter(t);
                p.x *= side;
                return p;
            }),
            zenith, .011, .014, 6, true);
    Axes along = orientation(0, std::atan(slope));
    for (double s : {-1., 1.}) {
        b.detail = seaGrey;
        b.patch(
            paint, 10, 1,
            [&](double u, double v) {
                V3 p = guide(std::lerp(rear, front, u)) + along.up * (s * .010);
                p.x = std::lerp(side * (shellWidth(p.y, p.z, sill) - .005), p.x, v);
                return p;
            },
            side * s > 0);
    }
    V3 centre = (guide(front) + guide(rear)) * .5;
    double run = fly::length(guide(front) - guide(rear)) * .5;
    b.detail = rubber;
    b.box(paint, centre, {.002, run, .010}, along);
    for (double s : {-1., 1.}) {
        b.detail = s > 0 ? gunmetal : seaGrey;
        b.box(paint, centre + out * .002 + along.up * (s * .0075), {.004, run, .0028}, along);
    }
    for (double y : {rear, front}) {
        V3 p = guide(y);
        double width = (line - shellWidth(y, p.z, sill)) * .5 + .006;
        b.detail = seaGrey;
        b.box(paint, p + out * (.009 - width), {width, .013, .013}, along);
        button(b, p + out * .009, out, .0052, alloy);
    }
    b.detail = skyGrey;
    b.sweep(paint, curve<16>([&](double t) { return base(std::lerp(aftBow, sill.edge.y, t)); }),
            zenith, .012, .012, 8, true);
    for (double y : {-.584, .291}) {
        V3 p = guide(y), foot = p + zenith * .011;
        V3 top = base(y) + out * .011 - zenith * .002;
        V3 r = unit(foot - top);
        b.detail = seaGrey;
        b.box(paint, (top + foot) * .5, {.5 * fly::length(foot - top) + .002, .033, .006},
              {r, north, cross(r, north)});
        b.box(paint, p + out * .007, {.006, .033, .014}, along);
        for (double s : {-1., 1.}) {
            button(b, p + out * .013 + along.forward * (s * .019), out, .005, gunmetal);
        }
    }
}

// Facing the pilot, an exposed cable passes under paired rollers
// immediately above the port and starboard placards (A.P. 4272C).
void rollers(Builder &b, double side) {
    Axes a = orientation(std::atan(.021 * side), std::atan(-.050));
    V3 inward = a.right * -side;
    auto axis = [=](double y) { return V3{.347 * side, 0, 1.145} + a.forward * (y / a.forward.y); };
    b.detail = enamel;
    b.box(paint, axis(.005) - inward * .009, {.008, .29, .011}, a);
    b.detail = gunmetal;
    b.box(paint, axis(.005) + a.up * .010, {.005, .29, .002}, a);
    b.rod(steel, axis(-.28) - a.up * .007, axis(.29) - a.up * .007, .0026, .0026, 6);
    for (double y : {-.263, -.175, -.114, .134, .195, .275}) {
        V3 hub = axis(y);
        b.detail = gunmetal;
        b.rod(paint, hub - inward * .002, hub + inward * .006, .010, .009, 8);
        button(b, hub + inward * .006, inward, .009, alloy);
        button(b, hub + inward * .009, inward, .004);
    }
}

template <size_t Corners, class F>
Rim<4 * Corners> rounded(double width, double height, double radius, F point) {
    return ring<4 * Corners>([&](size_t i) {
        double side = double(i / Corners);
        double a = .5 * pi * (side + double(i % Corners) / (Corners - 1));
        double x = (side == 0 || side == 3 ? 1 : -1) * (width - radius) + radius * std::cos(a);
        double z = (side <= 1 ? 1 : -1) * (height - radius) + radius * std::sin(a);
        return point(x, z);
    });
}

void releases(Builder &b) {
    // External port hand recess in the sliding moulding.
    const Sill sill;
    auto recess = [&](double x, double z, double depth) {
        double y = .064 - x;
        double height = hoodLip(y) - .042 + z;
        return V3{-shellWidth(y, height, sill) - depth, y, height};
    };
    auto hand = [&](double w, double h, double depth) {
        return rounded<3>(w, h, h * .56, [&](double x, double z) { return recess(x, z, depth); });
    };
    const auto bead = hand(.064, .018, .026), cavity = hand(.054, .010, .020);
    band(b, seaGrey, hand(.066, .021, .002), bead);
    band(b, gunmetal, bead, cavity);
    b.detail = rubber;
    cap(b, cavity, recess(0, 0, .020), -east);

    // The yellow release is flush on the port skin, forward of the upper
    // step. Conform the backing and the handle to the same curved panel.
    auto port = [](double x, double z, double lift) {
        double station = .702 - x, height = .971 + z;
        return V3{-halfHull(station, height) - lift, station, height};
    };
    auto release = [&](double w, double h, double lift) {
        return rounded<3>(w, h, .005, [&](double x, double z) { return port(x, z, lift); });
    };
    V3 normal =
        unit(cross(port(.001, 0, 0) - port(-.001, 0, 0), port(0, .001, 0) - port(0, -.001, 0)));
    const auto handle = release(.050, .015, .0034);
    band(b, enamel, release(.055, .019, .0007), handle);
    b.detail = rescue;
    cap(b, handle, port(0, 0, .0034), normal);
    button(b, port(.039, 0, .0036), normal, .004);
}

// A small convex rear-view mirror, biased towards the port quarter past
// the pilot's head. Its pole normal bisects the viewing and rearward rays.
void mirror(Builder &b) {
    constexpr V3 centre = mirrorCentre;
    constexpr double radius = mirrorRadius;
    V3 n = mirrorNormal();
    V3 r = unit(cross(zenith, n)), up = cross(n, r);
    V3 sphere = centre - n * radius;
    constexpr int segments = 32;
    const auto section = ring<segments>([](size_t i) {
        double a = 2 * pi * i / segments;
        double c = std::cos(a), s = std::sin(a);
        return V3{c, 0, s} / std::sqrt(std::sqrt(c * c * c * c + s * s * s * s));
    });
    auto shell = [&](double w, double h, double depth) {
        return ring<segments>([&](size_t i) {
            double x = w * section[i].x, z = h * section[i].z;
            double y = std::sqrt(radius * radius - x * x - z * z);
            return sphere + r * x + up * z + n * (y + depth);
        });
    };
    auto rear = shell(.065, .025, -.016);
    auto rim = shell(.069, .029, .0015);
    auto lip = shell(.065, .025, .003);
    auto lens = shell(.062, .022, 0);
    band(b, enamel, rear, rim);
    cap(b, rear, centre - n * .016, -n, paint, true);
    band(b, gunmetal, rim, lip);
    band(b, rubber, lip, lens);

    // On a sphere n=(p-c)/R. Perspective interpolation followed by a
    // normalize therefore recovers a radial normal even on the chords.
    auto inner = shell(.031, .011, 0);
    b.detail = -1;
    auto pole = uint32_t(b.vertices.size());
    emit(b, centre, n, steel);
    for (int i = 0; i < segments; ++i) {
        for (auto p : {inner[i], lens[i]}) {
            emit(b, p, (p - sphere) / radius, steel);
        }
        uint32_t a = pole + 1 + 2 * i, c = pole + 1 + 2 * ((i + 1) % segments);
        face(b, pole, a, c);
        face(b, a, a + 1, c + 1);
        face(b, a, c + 1, c);
    }

    V3 anchor = arch(.456) - zenith * .016;
    b.detail = gunmetal;
    b.box(paint, anchor, {.027, .015, .009});
    V3 ball = centre - n * .024;
    b.rod(paint, anchor, ball, .009, .006, 8);
    b.rod(paint, ball - n * .005, centre - n * .012, .007, .015, 10);
    button(b, ball - n * .005, -n, .007, alloy);
    for (double s : {-1., 1.}) {
        button(b, anchor + east * (s * .018) - zenith * .009, -zenith, .0036, alloy);
    }
}

void compassShelf(Builder &b) {
    // Top surface coincides with the 44 mm E2a stand-by compass base.
    constexpr V3 base{.183, .319, 1.543};
    V3 r = unit(V3{.489, -.183, 0}), f = cross(zenith, r);
    b.detail = enamel;
    b.box(paint, base - zenith * .003, {.031, .025, .003}, {r, f, zenith});
    V3 foot = base + f * .022 - zenith * .004;
    V3 top = arch(.695) - east * .009;
    V3 web = unit(top - foot), across = unit(cross(web, zenith));
    b.box(paint, (top + foot) * .5, {.018, .5 * fly::length(top - foot), .0045},
          {across, web, cross(across, web)});
    for (double s : {-1., 1.}) {
        button(b, base + r * (s * .025), zenith, .0035, alloy);
    }
}

} // namespace

void armourGlass(Builder &b) {
    auto save = b.detail, part = b.part;
    b.part = b.detail = 0;
    size_t start = b.vertices.size();
    cap(b, opening(), pane(0, .705), outward(), windscreen);
    for (size_t i = start; i < b.vertices.size(); ++i) {
        auto &v = b.vertices[i];
        v.param.x = v.point.x / .304f + .5f;
        v.param.y = (v.point.y - .449f) / .581f;
    }
    b.part = part;
    b.detail = save;
}

void hoodGlass(Builder &b) {
    // Sample the remaining clear arc between the two straight mouldings.
    // Coordinates at the front bow and on the rails share the same cuts
    // as the opaque skirt. The surface normal is independent of the trim.
    constexpr int n = 40, rows = 20;
    const Sill sill;
    const auto front =
        curve<n>([&](double u) { return arch(std::lerp(1 - sill.start, sill.start, u)); });
    auto base = uint32_t(b.vertices.size());
    for (int j = 0; j <= rows; ++j) {
        double v = double(j) / rows;
        double cut = cutoff(std::lerp(aftBow, sill.edge.y, v));
        for (int i = 0; i <= n; ++i) {
            double u = double(i) / n, t = std::lerp(cut, 1 - cut, u);
            double y = std::lerp(aftBow, front[i].y, v);
            V3 p = hoodPoint(t, y), axis = railPoint(y);
            // Ellipse tangent scaled by width*cos(angle). The cut ends
            // before either pole, keeping the scale strictly positive.
            V3 tangent{axis.x * axis.x - p.x * p.x, 0, -(p.z - axis.z) * p.x};
            V3 along = hoodPoint(t, y + .00001) - hoodPoint(t, y - .00001);
            b.vertices.push_back({pack(p, glass),
                                  pack(unit(cross(tangent, along)), b.occlusion),
                                  {float(u), float(v), 0, 0}});
        }
    }
    b.grid(base, n, rows);
}

void quarterGlass(Builder &b, double pillar) {
    // At a given rail station v, join the rail to the upright by a chord.
    // Add the bow's departure from its own chord, attenuating it as the
    // square of the remaining width. This keeps all three boundaries and
    // gives a unique tangent plane at the point where both rails meet.
    const Sill sill;
    const V3 start = sill.edge, top = frontPane(1, 0), apex = sill.apex;
    auto bow = [=](double t) { return arch(std::lerp(sill.start, .5 + pillar, t)); };
    auto rail = [=](double v) { return sill.quarter(v); };
    auto slope = [](const auto &curve, double s) {
        constexpr double h = .00001;
        return (curve(s + h) - curve(s - h)) * (.5 / h);
    };

    constexpr int steps = 14;
    auto base = uint32_t(b.vertices.size());
    for (int j = 0; j <= steps; ++j) {
        double v = double(j) / steps, w = 1 - v;
        V3 a = rail(v), c = top * w + apex * v, da = slope(rail, v);
        for (int i = 0; i <= steps - j; ++i) {
            double t = j == steps ? 0. : double(i) / (steps - j);
            V3 delta = bow(t) - (start * (1 - t) + top * t);
            V3 p = a * (1 - t) + c * t + delta * (w * w);
            V3 dt = j == steps ? top - apex : c - a + (slope(bow, t) - (top - start)) * (w * w);
            V3 dv = da * (1 - t) + (apex - top) * t - delta * (2 * w);
            b.vertices.push_back({pack(p, windscreen),
                                  pack(unit(cross(dv, dt)), b.occlusion),
                                  {float(t * w), float(v), 0, 0}});
        }
    }

    // Reuse positions and normals by symmetry. A triangular lattice needs
    // only one vertex at the tip and never emits a zero-area triangle.
    auto end = uint32_t(b.vertices.size());
    for (uint32_t i = base; i < end; ++i) {
        auto vertex = b.vertices[i];
        vertex.point.x *= -1;
        vertex.normal.x *= -1;
        b.vertices.push_back(vertex);
    }
    for (auto begin : {base, end}) {
        auto row = begin;
        for (int n = steps; n > 0; --n) {
            for (int i = 0; i < n; ++i) {
                uint32_t a = row + i, c = a + n + 1;
                face(b, a, a + 1, c, begin == base);
                if (i + 1 < n) {
                    face(b, a + 1, c + 1, c, begin == base);
                }
            }
            row += n + 1;
        }
    }
}

void framing(Builder &b) {
    auto part = b.part, detail = b.detail, occlusion = b.occlusion;
    b.part = 0;
    b.occlusion = 1;
    wiper(b, casing(b));
    clips(b);
    fairing(b);
    for (double side : {-1., 1.}) {
        track(b, side);
        rollers(b, side);
    }
    releases(b);
    mirror(b);
    compassShelf(b);
    b.part = part;
    b.detail = detail;
    b.occlusion = occlusion;
}
} // namespace fly::wyvern
