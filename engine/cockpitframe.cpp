#include "cockpit.hpp"
#include "cockpit_faces.hpp"

namespace fly::wyvern {
namespace {
// Mount coordinates run right and up as seen by the operator. Units are
// metres in the aircraft frame. The datum for a panel is its exposed face.
struct Mount {
    V3 centre, right = east, up = north;

    V3 normal() const { return cross(right, up); }

    V3 at(double x, double y, double h = 0.) const {
        return centre + right * x + up * y + normal() * h;
    }

    Mount offset(double x, double y, double h = 0.) const { return {at(x, y, h), right, up}; }

    Mount turned(double a) const {
        double c = std::cos(a), s = std::sin(a);
        return {centre, right * c - up * s, right * s + up * c};
    }
};

struct Surface {
    Finish finish;
    float tint;

    constexpr Surface(Finish m, float t = 0) : finish(m), tint(t) {}
};

constexpr Surface alloy{seatFrame, 7}, brass{steel, 9}, ivory{rocker, 4};
constexpr Surface yellow{seatFrame, 3}, knurled{rocker, 15}, enamel{seatFrame, 1};

struct Cabin {
    Builder &b;

    uint32_t vertex(Surface s, V3 p, V3 n, float u, float v) {
        uint32_t index = b.vertices.size();
        b.vertices.push_back({pack(p, s.finish), pack(n, b.occlusion), {u, v, b.part, s.tint}});
        return index;
    }

    // Open-backed sheet against a supporting surface. All winding is in
    // body space, including parts installed on the opposite wall.
    void sheet(Surface s, V3 a, V3 c, V3 d, V3 e, V3 outward) {
        V3 n = unit(cross(d - a, e - c));
        if (dot(n, outward) < 0) {
            n = -n;
            std::swap(c, e);
        }
        auto i = vertex(s, a, n, 0, 0);
        vertex(s, c, n, 1, 0);
        vertex(s, d, n, 1, 1);
        vertex(s, e, n, 0, 1);
        b.indices.insert(b.indices.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
    }

    void plate(Surface s, Mount m, double w, double h, double depth = 0.) {
        V3 a = m.at(-w, -h), c = m.at(w, -h), d = m.at(w, h), e = m.at(-w, h);
        V3 n = m.normal();
        sheet(s, a, c, d, e, n);
        if (depth > 0) {
            V3 v = n * depth;
            sheet(s, a, a - v, c - v, c, -m.up);
            sheet(s, c, c - v, d - v, d, m.right);
            sheet(s, d, d - v, e - v, e, m.up);
            sheet(s, e, e - v, a - v, a, -m.right);
        }
    }

    // A clipped octagonal casting with a folded rim. Flat walls meet a
    // shallow top bevel so sunlight catches the edge at grazing angles.
    void casting(Surface s, Mount m, double w, double h, double depth, double cut = .005) {
        std::array<V3, 8> edge{m.at(-w + cut, -h), m.at(w - cut, -h), m.at(w, -h + cut),
                               m.at(w, h - cut),   m.at(w - cut, h),  m.at(-w + cut, h),
                               m.at(-w, h - cut),  m.at(-w, -h + cut)};
        double bevel = std::min(depth * .45, .0014);
        V3 n = m.normal();
        uint32_t base = b.vertices.size();
        for (auto v : edge) {
            vertex(s, v, n, float(.5 + dot(v - m.centre, m.right) / (2 * w)),
                   float(.5 + dot(v - m.centre, m.up) / (2 * h)));
        }
        for (uint32_t j = 1; j < 7; ++j) {
            b.indices.insert(b.indices.end(), {base, base + j, base + j + 1});
        }
        for (size_t j = 0; j < 8; ++j) {
            auto a = edge[j], c = edge[(j + 1) % 8];
            auto lower = [&](V3 p) {
                V3 delta = p - m.centre;
                return p +
                       (m.right * (dot(delta, m.right) / w) + m.up * (dot(delta, m.up) / h) - n) *
                           bevel;
            };
            V3 u = lower(a), v = lower(c), drop = n * (depth - bevel);
            sheet(s, a, u, v, c, n);
            sheet(s, u, u - drop, v - drop, v, u - m.centre);
        }
    }

    // Small turned controls use one exposed end cap. The ring is welded
    // except at the wrap of the knurling chart. Keep the end face planar.
    void button(Surface s, Mount m, double r, double height, int sides = 8, double taper = 1.) {
        uint32_t base = b.vertices.size();
        bool wrap = s.finish == rocker && s.tint == knurled.tint;
        V3 n = m.normal();
        for (int j = 0; j < sides + wrap; ++j) {
            double a = j * (2 * pi / sides), c = std::cos(a), d = std::sin(a);
            V3 radial = m.right * c + m.up * d;
            V3 p = m.centre + radial * r;
            V3 q = m.centre + n * height + radial * (r * taper);
            V3 side = unit(radial * height + n * (r * (1. - taper)));
            float u = float(j) / sides;
            vertex(s, p, side, u, 0);
            vertex(s, q, unit(side + n * .26), u, 1);
            if (j == sides) {
                break;
            }
            vertex(s, q, n, .5f, .5f);
            auto i = base + 3 * j;
            auto k = base + 3 * ((j + 1) % (sides + wrap));
            b.indices.insert(b.indices.end(), {i, k, k + 1, i, k + 1, i + 1});
            if (j >= 2) {
                b.indices.insert(b.indices.end(), {base + 2, i - 1, i + 2});
            }
        }
    }

    void cable(Surface s, std::span<const V3> path, double r, int sides = 6) {
        b.detail = s.tint;
        b.sweep(s.finish, path, zenith, r, r, sides);
        b.detail = 0;
    }

    void shaft(Surface s, V3 a, V3 c, double r, int sides = 6) {
        cable(s, std::array{a, c}, r, sides);
    }

    void label(Mount m, double x, double y, std::string_view text, double height = .005) {
        cockpitLabel(b, m.at(x, y), m.right, m.up, height, text);
    }

    void pin(Mount m, double x, double y) { cockpitBolt(b, m.at(x, y), m.normal(), .0032); }

    void toggle(Mount m, double x, double y, double direction) {
        button(steel, m.offset(x, y), .0066, .0031, 6);
        V3 a = m.at(x, y, .0026), c = m.at(x, y + direction * .007, .019);
        V3 up = unit(c - a);
        button(steel, {a, m.right, cross(up, m.right)}, .0024, fly::length(c - a), 6, 1.24);
    }

    void knob(Mount m, double x, double y, double angle) {
        auto hub = m.offset(x, y);
        plate(ivory, hub.turned(angle).offset(0., .007, .01925), .0015, .0056);
        button(knurled, hub.offset(0, 0, .003), .014, .016, 12, .93);
        button(instrument, hub, .018, .003, 10);
    }

    void enclosure();
    void footwells();
    void perforatedWeb();
    void shelves(double side);
    void portShelf();
    void starboardShelf();
    void walls();
    void services();
    void underPanel();
};

constexpr double rear = -.59, front = .72, floorZ = .292;
constexpr double shelfZ = .824, wallX = .362;
constexpr double inner = .221, outer = .344;

double lining(double y) {
    if (y < -.28) {
        return std::lerp(.326, wallX, (y - rear) / (-.28 - rear));
    }
    if (y > .43) {
        return std::lerp(wallX, .269, (y - .43) / (front - .43));
    }
    return wallX;
}

void Cabin::enclosure() {
    // At each end the hood opening tapers to a point. Terminate it with
    // one triangle instead of collapsing the whole last row of a grid.
    for (double end : {rear, front}) {
        bool aft = end == rear;
        double tip = aft ? -1.58 : 1.30;
        auto height = [&](double y) {
            return aft ? 1.070 - .106 * (y - rear) : 1.036 + .171 * (y - front);
        };
        auto corner = [&](double y) { return V3{railPoint(y).x, y, height(y)}; };
        auto mirror = [](V3 p) { return V3{-p.x, p.y, p.z}; };
        V3 a = corner(end), rail = railPoint(end);
        for (int i = 1; i <= 16; ++i) {
            double y = std::lerp(end, tip, i / 16.);
            V3 c = corner(y), next = railPoint(y);
            if (i != 16) {
                sheet(enamel, a, c, mirror(c), mirror(a), zenith);
            } else {
                V3 n = unit(cross(north - zenith * (aft ? .106 : -.171), -east));
                auto k = vertex(enamel, aft ? mirror(a) : a, n, 0, 0);
                vertex(enamel, c, n, .5f, 1);
                vertex(enamel, aft ? a : mirror(a), n, 1, 0);
                b.indices.insert(b.indices.end(), {k, k + 1, k + 2});
            }
            sheet(panel, a, c, next, rail, -east);
            sheet(panel, mirror(a), mirror(c), mirror(next), mirror(rail), east);
            a = c;
            rail = next;
        }
        V3 rim = corner(end), foot{lining(end), end, floorZ};
        sheet(panel, foot, mirror(foot), mirror(rim), rim, aft ? north : -north);
    }

    // The upper return is fitted to the same rail curve as the hood.
    // The lower edge follows the seat and footbox, leaving space at the
    // elbow for both sets of wall-mounted instruments.
    constexpr double stations[]{rear, -.51, -.43, -.35, -.28, -.17, -.07, .06,  .19,
                                .29,  .39,  .43,  .49,  .55,  .61,  .67,  front};
    for (double side : {-1., 1.}) {
        auto wall = [&](double y) {
            V3 rim = railPoint(y);
            rim.x *= side;
            V3 foot{side * lining(y), y, floorZ};
            V3 upper{foot.x, y, 1.022};
            return std::array{foot, upper, rim};
        };
        auto a = wall(rear);
        for (double y : {-.28, .43, front}) {
            auto c = wall(y);
            sheet(texturePlate, a[0], c[0], c[1], a[1], east * -side);
            a = c;
        }
        constexpr int edges = int(std::size(stations)) - 1;
        b.detail = enamel.tint;
        b.patch(
            enamel.finish, edges, 1,
            [&](double u, double v) {
                double t = u * edges;
                int i = std::min(int(t), edges - 1);
                auto p = wall(std::lerp(stations[i], stations[i + 1], t - i));
                return p[1] + (p[2] - p[1]) * v;
            },
            side > 0.);
        b.detail = 0;
        for (double y : {-.475, -.277, -.082, .049, .218, .405}) {
            Mount rib{{side * (lining(y) - .0085), y, .885}, north * -side, zenith};
            plate(seatFrame, rib, .011, .132, .009);
            plate(panel, rib.offset(0., 0., .0025), .005, .132, .0025);
        }
        // Double skin and the flanged web immediately below the rail.
        b.box(instrument, {side * .356, .075, 1.018}, {.007, .355, .005});
    }

    // The rear deck carries a circular inspection cover and a separate
    // clipped hatch. Both follow the sloping deck behind the ejection rail.
    auto deck = [](double x, double y) {
        return Mount{{x, y, 1.070 - .106 * (y - rear)}, east, unit(north - zenith * .106)};
    };
    Mount hatch = deck(0., -1.112).offset(0, 0, .004);
    casting(instrument, hatch, .096, .084, .004, .031);
    for (double x : {-.074, .074}) {
        for (double y : {-.063, .063}) {
            pin(hatch, x, y);
        }
    }
    Mount cover = deck(0., -.824);
    button(dark, cover, .078, .004, 18);
    button(seatFrame, cover.offset(0, 0, .004), .068, .003, 18);
    plate(instrument, cover.offset(0., 0., .009), .031, .005, .002);
    for (int i = 0; i < 6; ++i) {
        pin(cover.turned(i * pi / 3).offset(0, 0, .007), 0, .059);
    }
}

void Cabin::footwells() {
    // The pedal mechanism carries the raised heel runners. Fit the
    // flush tread plates into a single floor beneath both feet.
    auto floorStrip = [&](double y0, double y1, double x0, double x1) {
        sheet(panel, {-x0, y0, floorZ}, {x0, y0, floorZ}, {x1, y1, floorZ}, {-x1, y1, floorZ},
              zenith);
    };
    floorStrip(rear, -.28, lining(rear), wallX);
    floorStrip(-.28, .39, wallX, wallX);
    floorStrip(.39, front, .046, .046);
    for (double side : {-1., 1.}) {
        double c = .214 * side;
        plate(texturePlate, {{.130 * side, .555, floorZ}}, .084, .165);
        sheet(panel, {c, .39, floorZ}, {side * wallX, .39, floorZ}, {side * wallX, .43, floorZ},
              {c, .43, floorZ}, zenith);
        sheet(panel, {c, .43, floorZ}, {side * wallX, .43, floorZ},
              {side * lining(front), front, floorZ}, {c, front, floorZ}, zenith);
    }
    Mount vent{{0., .314, floorZ + .006}};
    casting(instrument, vent, .035, .043, .006);
    for (int i = -2; i <= 2; ++i) {
        Mount blade = vent.offset(0, .014 * i, .002);
        blade.up = unit(north - zenith * .47);
        plate(alloy, blade, .027, .005, .001);
    }
}

void Cabin::perforatedWeb() {
    // Fig. 2 shows the pierced web inboard of the starboard console.
    // Each cell joins a square perimeter to a drawn-in metal flange.
    // Open holes reveal the dark offset service bay at grazing angles.
    Mount face{{inner, .116, .723}, -north, zenith};
    for (double y : {-.043, .043}) {
        for (double x : {-.043, .043}) {
            Mount cell = face.offset(x, y);
            auto base = uint32_t(b.vertices.size());
            constexpr int sides = 12;
            for (int i = 0; i < sides; ++i) {
                double a = 2 * pi * (i + .5) / sides;
                double u = std::cos(a), v = std::sin(a);
                V3 radial = cell.right * u + cell.up * v;
                double r = .043 / std::max(std::abs(u), std::abs(v));
                vertex(alloy, cell.centre + radial * r, cell.normal(), 0, 0);
                vertex(alloy, cell.centre + radial * .026, unit(cell.normal() - .38 * radial), 0,
                       1);
                vertex(alloy, cell.centre + radial * .024 - cell.normal() * .009, -radial, 1, 1);
                uint32_t j = base + 3 * i, k = base + 3 * ((i + 1) % sides);
                b.indices.insert(b.indices.end(), {j, k, k + 1, j, k + 1, j + 1, j + 1, k + 1,
                                                   k + 2, j + 1, k + 2, j + 2});
            }
        }
    }
    plate(dark, face.offset(0., 0., -.032), .086, .086);
}

void Cabin::shelves(double side) {
    constexpr double mid = .5 * (inner + outer);
    Mount top{{side * mid, .075, shelfZ}};
    // The folded back and flange are separate from the recessed service
    // covers. Leave the lower bay open for the handpump and foot space.
    if (side > 0) {
        b.box(instrument, {.340, .075, .835}, {.004, .354, .011});
        b.box(seatFrame, {.230, -.125, .682}, {.009, .155, .127});
        b.box(seatFrame, {.230, .316, .682}, {.009, .114, .127});
        b.box(seatFrame, {.230, .116, .596}, {.009, .086, .041});
        perforatedWeb();
    } else {
        // The handwheel is on the side of the shelf, vertically below
        // the trim switches. Fold the web around its recessed hub.
        // The entire throttle quadrant, including its pivots, starts on this pad.
        plate(texturePlate, {{-.2845, .0635, .850}}, .0595, .1415, .026);
        b.box(seatFrame, {-.230, -.201, .682}, {.009, .079, .127});
        // The API and flap quadrant sit in a second recess. Its depth
        // clears the pilot's knee even at the forward pedal stop.
        b.box(seatFrame, {-.246, .008, .682}, {.025, .008, .127});
        b.box(seatFrame, {-.246, .374, .682}, {.025, .056, .127});
        b.box(seatFrame, {-.246, .167, .594}, {.025, .151, .039});
        plate(dark, {{-.260, .167, .721}, north, zenith}, .151, .088);
        b.box(seatFrame, {-.230, -.061, .619}, {.009, .061, .064});
        Mount pocket{{-.256, -.061, .746}, north, zenith};
        plate(dark, pocket, .061, .063);
        for (double end : {-1., 1.}) {
            double y = pocket.centre.y + end * .061;
            plate(seatFrame, {{-.2385, y, .746}, east * end, zenith}, .0175, .063);
        }
        plate(seatFrame, {{-.2385, -.061, .683}}, .0175, .061);
    }
    plate(panel, top, .5 * (outer - inner), .355, .015);
    b.box(panel, {side * .245, .075, .559}, {.025, .355, .005});
    for (double y : {-.249, .021, .409}) {
        b.box(instrument, {side * .228, y, .433}, {.010, .013, .141});
        shaft(seatFrame, {side * .228, y, .392}, {side * .339, y, .635}, .009, 7);
    }
}

void Cabin::portShelf() {
    // A.P. 4272C Part VI, fig. 1. The elevator trim wheel is recessed in
    // the inboard edge of the shelf, clear of the seat's port thigh guard.
    Mount trim{{-.222, -.061, .746}, north, zenith};
    auto rim = [&](double t) {
        double a = t * (2 * pi);
        return trim.at(.051 * std::cos(a), .051 * std::sin(a));
    };
    b.detail = alloy.tint;
    b.tube(alloy.finish, trim.centre, trim.normal(), .051, .007, 24);
    b.detail = 0;
    for (int i = 0; i < 12; i++) {
        shaft(instrument, rim(i / 12. - .002), rim(i / 12. + .002), .0076, 9);
    }
    for (double a : {0., 2 * pi / 3, -2 * pi / 3}) {
        plate(instrument, trim.turned(a).offset(0., .023, .0035), .0045, .023, .007);
    }
    button(alloy, trim.offset(0, 0, -.034), .011, .040);
    pin(trim.offset(0, 0, .006), 0, 0);
    Mount indicator{{-.232, -.157, .829}};
    plate(instrument, indicator, .009, .031, .005);
    for (int i = -3; i <= 3; ++i) {
        plate(ivory, indicator.offset(-.003, .007 * i, .0002), i == 0 ? .005 : .0025, .00055);
    }
    plate(yellow, indicator.offset(.0045, .003, .001), .002, .003);

    // Fig. 1 places both trim switches just under the H.P. cock,
    // with the push-and-turn tailwheel lock further aft.
    Mount switches{{-.240, -.037, .852}, north, -east};
    for (double x : {-.020, .020}) {
        toggle(switches, x, -.003, 0.);
        label(switches, x, .008, x < 0 ? "AIL" : "RUD", .0043);
    }
    plate(panel, switches, .035, .013, .002);
    Mount tailwheel{{-.232, -.232, shelfZ}, north, -east};
    button(steel, tailwheel, .010, .004);
    button(rocker, tailwheel.offset(0., 0., .004), .007, .019);
    plate(instrument, tailwheel.offset(0., 0., .028), .017, .005, .006);
    label(tailwheel, -.024, .004, "LOCK", .0046);

    Mount control{{-.291, -.140, .875}, north, -east};
    for (double x : {-.024, .024}) {
        Mount scale = control.offset(x, 0.);
        button(alloy, scale, .022, .002, 12);
        button(x < 0 ? Surface{panel} : ivory, scale.offset(0., 0., .002), .020, .002, 12);
        plate(rocker, scale.turned(x < 0 ? 1.8 : 1.4).offset(0., 0., .011), .005, .018, .007);
        pin(scale.offset(0., 0., .011), 0., 0.);
    }
    pin(control, -.040, .026);
    pin(control, .040, -.026);
    casting(instrument, control, .052, .037, .051, .010);
    Mount suit{{-.289, -.243, .835}, north, -east};
    label(suit, 0., .032, "SUIT AIR");
    knob(suit, 0., .005, pi * .5);
    plate(instrument, suit, .029, .042, .011);

    // Starting pitch button and separate fine pitch override immediately
    // forward of the damper. The transfer selector has four detents.
    Mount pitch{{-.241, .127, .852}, north, -east};
    toggle(pitch, -.031, -.004, 1.);
    label(pitch, -.031, .009, "FINE");
    button(steel, pitch.offset(.004, 0.), .012, .003);
    button(rocker, pitch.offset(.004, 0., .003), .009, .008);
    label(pitch, .031, .005, "START");
    label(pitch, .031, -.004, "PITCH");
    plate(panel, pitch, .046, .015, .002);

    Mount fuel{{-.281, .266, .836}};
    label(fuel, .009, .043, "FUEL TANKS", .0062);
    Mount transfer = fuel.offset(.010, -.017);
    knob(transfer, 0., 0., 0.);
    label(transfer, 0., .026, "OUTER WING");
    label(transfer, .029, 0., "INNER");
    label(transfer, 0., -.025, "FUSELAGE");
    label(transfer, -.029, 0., "DROP");
    button(instrument, fuel.offset(-.035, .028), .009, .006);
    button(light, fuel.offset(-.035, .028, .006), .0065, .004, 8, .70);
    pin(fuel, .043, -.046);
    pin(fuel, -.043, .046);
    casting(panel, fuel, .052, .056, .012, .008);

    // The flap quadrant sits in the recess forward of the trim wheel.
    // The yellow release is separate from the black selector lever.
    Mount flaps{{-.244, .102, .749}, north, zenith};
    label(flaps, .005, -.044, "FLAPS", .0065);
    for (int i = 0; i < 4; ++i) {
        Mount scale = flaps.turned(.82 - .55 * i);
        plate(ivory, scale.offset(0., .033, .0002), .0008, .004);
    }
    label(flaps, .042, .031, "UP");
    label(flaps, -.048, .031, "DOWN");
    plate(steel, flaps.turned(.82).offset(0., .025, .004), .004, .031, .004);
    button(instrument, flaps.offset(0., 0., .004), .010, .006);
    button(rocker, flaps.offset(.040, .038, .004), .011, .018);
    shaft(instrument, flaps.at(.057, -.018), flaps.at(.066, .014, .016), .004);
    button(yellow, flaps.offset(.066, .014, .012), .008, .015);
    casting(panel, flaps, .075, .057, .016, .013);

    // Fig. 1 nos. 17 and 18 are below the throttle and viewed obliquely.
    // Reuse the instrument panel's physical bezels and filtered face atlas.
    Mount gauges{{-.242, .242, .728}, north, unit(zenith - east * .094)};
    cockpitInstrument(b, airPosition, gauges.at(.010, .025), gauges.right, gauges.up, .038);
    cockpitInstrument(b, airTemperature, gauges.at(-.022, -.045), gauges.right, gauges.up, .023);
    pin(gauges, -.047, .064);
    pin(gauges, .047, -.064);
    label(gauges, .027, -.045, "AIR TEMP");
    casting(texturePlate, gauges, .059, .077, .027, .011);
}

void Cabin::starboardShelf() {
    // Fig. 3 shows the twin ten-channel VHF selectors arranged across
    // the shelf. The receiver selector is between the two dials.
    Mount vhf{{.277, -.031, .835}, -north, east};
    for (double y : {-.026, .026}) {
        auto disc = vhf.offset(.008, y);
        knob(disc, 0, 0, y < 0 ? -.65 : 1.28);
        for (int i = 0; i < 10; ++i) {
            plate(ivory, disc.turned(i * (.2 * pi)).offset(0., .021, .0003), .0007, .0019);
        }
        label(disc, -.032, 0., y < 0 ? "RT1" : "RT2");
    }
    toggle(vhf, -.017, 0., -1.);
    label(vhf, -.022, -.014, "OFF");
    label(vhf, -.022, .014, "REL");
    pin(vhf, -.027, .041);
    pin(vhf, .027, -.041);
    casting(texturePlate, vhf, .037, .050, .011, .006);

    // Generator field breaker and ground/flight switch. The small panel
    // ahead of the VHF box carries flight instrument and camera switches.
    Mount power{{.278, -.124, .843}, -north, east};
    toggle(power, -.022, -.004, 1.);
    label(power, -.022, .014, "FLIGHT");
    label(power, -.022, -.018, "GROUND");
    button(steel, power.offset(.021, .011), .011, .005, 8);
    button(rocker, power.offset(.021, .011, .005), .008, .010);
    label(power, .021, .032, "GEN");
    toggle(power, .024, -.028, -1.);
    toggle(power, -.022, .032, -1.);
    pin(power, -.038, -.038);
    pin(power, .038, .038);
    casting(panel, power, .048, .048, .019);
    Mount selectors{{.279, .126, .834}, -north, east};
    constexpr std::string_view names[]{"D.G.", "COMP", "HEAT", "CAM"};
    for (int i = 0; i < 4; ++i) {
        double x = (i - 1.5) * .037;
        toggle(selectors, x, .009, i < 2 ? 1 : -1);
        label(selectors, x, .029, names[i]);
    }
    for (int i = -1; i <= 1; ++i) {
        toggle(selectors, .037 * i, -.028, i == 0 ? 1 : -1);
    }
    label(selectors, 0., -.008, "BEACON     MIX     R/T");
    pin(selectors, -.086, .040);
    pin(selectors, .086, -.040);
    casting(instrument, selectors, .096, .050, .010, .007);

    // Receiver and altitude controls aft of the master switches. The
    // ZBX box stands on the outboard side, with the larger limit
    // adjustment and its bright annulus facing the pilot.
    Mount limits{{.278, -.227, .831}, -north, east};
    button(alloy, limits.offset(-.020, -.025), .020, .003, 12);
    button(knurled, limits.offset(-.020, -.025, .003), .011, .010, 10);
    label(limits, .021, -.014, "LIMIT");
    label(limits, .021, -.028, "ALT");
    Mount beaconBox = limits.offset(0., .024, .029);
    label(beaconBox, 0., .010, "ZBX");
    toggle(beaconBox, -.019, -.002, 1.);
    toggle(beaconBox, .019, -.002, -1.);
    casting(texturePlate, beaconBox, .039, .018, .029);
    casting(panel, limits, .047, .049, .007);
    // Fig. 3, first edition, places the wing fold interlock behind the
    // seat. Both selectors are coupled and parked for flight.
    b.box(panel, {.275, -.332, .730}, {.052, .055, .048});
    Mount fold{{.275, -.329, .795}, -north, east};
    casting(instrument, fold, .047, .049, .017, .009);
    label(fold, 0., .037, "WING FOLD", .0056);
    for (double x : {-.013, .013}) {
        plate(dark, fold.offset(x, .001, .001), .006, .022, .001);
        shaft(steel, fold.at(x, -.013), fold.at(x, -.020, .037), .004);
    }
    b.box(rocker, fold.at(0., -.020, .037), {.008, .024, .007});
    b.box(steel, fold.at(0., -.020, .037), {.0086, .004, .008});
    toggle(fold, -.032, .002, -1.);
    label(fold, 0., -.036, "SPREAD");
}

void Cabin::walls() {
    // Sliding hood. Separate forward-swept release, winding crank, and
    // exposed spindle below the starboard electrical panel (figs. 1, 3).
    // Both placards follow the sloping upper rail, above its rollers.
    // The limit is 205 knots in A.P. 4272C Part II, paragraph 67(v).
    for (double side : {-1., 1.}) {
        double station = side < 0 ? .153 : .116;
        Mount tag{{side * .365, station, 1.180 - .05 * station}, north * -side, zenith};
        tag = tag.turned(-side * std::atan(.05));
        double width = side < 0 ? .036 : .048;
        for (double x : {width - .006, .006 - width}) {
            pin(tag, x, .009);
            pin(tag, x, -.009);
        }
        if (side < 0.) {
            label(tag, 0., .0084, "DEPRESS", .0058);
            label(tag, 0., 0., "TO JETTISON", .0058);
            label(tag, 0., -.0084, "COUPE", .0058);
        } else {
            label(tag, 0., .0054, "DO NOT OPEN COUPE", .0055);
            label(tag, 0., -.0054, "OVER 205 KNOTS", .0055);
        }
        casting(enamel, tag, width, .015, .008, .003);
    }
    Mount release{{-.345, .136, 1.096}, north, zenith};
    button(steel, release.offset(.004, -.020), .007, .005);
    button(steel, release, .012, .005, 10);
    Mount lever = release.turned(.925).offset(0., 0., .011);
    plate(yellow, lever.offset(0., .047), .0075, .052, .006);
    button(yellow, lever.offset(0., .094), .013, .010, 12);
    pin(lever, 0., 0.);
    casting(instrument, release.offset(0., -.010), .017, .020, .034);

    // The original port equipment tray below the lever carries a
    // removable screwed cover. Its rim clears the full throttle arc.
    Mount tray{{-.352, .092, 1.015}, north, zenith};
    for (double u : {-.060, .060}) {
        pin(tray, u, -.028);
        pin(tray, u, .028);
    }
    plate(instrument, tray.offset(0., .012, .002), .047, .004, .002);
    casting(panel, tray, .068, .036, .014);
    Mount winding{{.338, .043, .908}, -north, zenith};
    button(alloy, winding, .020, .014, 10, .78);
    button(steel, winding.offset(0., 0., .014), .008, .016, 8);
    Mount crank = winding.turned(-.36).offset(0., 0., .037);
    plate(alloy, crank.offset(0., .041), .008, .045, .007);
    pin(crank, 0, 0);
    button(steel, crank.offset(0., .082), .007, .012);
    button(knurled, crank.offset(0., .082, .012), .010, .039, 10, 1.16);
    pin(crank.offset(0., .082, .051), 0, 0);
    casting(instrument, winding, .024, .018, .024);

    // Recessed louvres and the two adjustable floodlamp housings visible
    // on the walls of figs. 1 and 3. Their glass stays unlit in daylight.
    for (double side : {-1., 1.}) {
        Mount vent{{side * .348, side > 0 ? -.011 : -.050, .978}, north * -side, zenith};
        Mount blade{vent.at(0., 0., .0035), vent.right, unit(zenith + vent.normal() * .31)};
        for (int i = -1; i <= 1; ++i) {
            plate(alloy, {blade.centre + zenith * (.021 * i), blade.right, blade.up}, .0205, .009,
                  .0015);
        }
        pin(vent, 0, .041);
        pin(vent, 0, -.041);
        plate(dark, vent.offset(0, 0, .0005), .021, .034);
        casting(instrument, vent, .028, .048, .014);
        Mount arm{{side * .358, side > 0 ? .034 : .192, 1.082}, north * -side, zenith};
        V3 axis = unit(arm.normal() * .69 + north - zenith * .55);
        V3 across = unit(cross(zenith, axis));
        Mount lamp{arm.at(0., 0., .016), across, cross(axis, across)};
        button(light, lamp.offset(0., 0., .033), .013, .002, 10, .94);
        button(alloy, lamp.offset(0., 0., .030), .019, .003, 10);
        button(instrument, lamp, .010, .030, 10, 1.8);
        button(steel, arm, .009, .023);
        casting(panel, arm, .014, .017, .021);
    }

    // External lights. Slots and selector tips are physically separated
    // from the crank, which sits further inboard at the same station.
    Mount lights{{.343, .142, 1.025}, -north, zenith};
    constexpr std::string_view legends[]{"NAV", "DIM", "UP", "DOWN", "COL"};
    for (int i = 0; i < 5; ++i) {
        double x = (i - 2) * .031;
        label(lights, x, .029, legends[i], .0056);
        toggle(lights, x, .011, i == 1 ? 0 : -1);
        if (i < 3) {
            toggle(lights, x, -.021, i == 2 ? 0 : -1);
        }
    }
    label(lights, .048, -.023, "MORSE");
    button(steel, lights.offset(.049, -.006), .009, .004);
    button(rocker, lights.offset(.049, -.006, .004), .0065, .009);
    pin(lights, -.075, .031);
    pin(lights, .075, -.031);
    casting(panel, lights, .084, .037, .035);
    Mount dimmers{{.339, -.142, 1.018}, -north, zenith};
    label(dimmers, 0., .031, "COCKPIT");
    toggle(dimmers, -.038, .022, 1.);
    toggle(dimmers, .038, .022, -1.);
    for (double x : {-.024, .024}) {
        knob(dimmers, x, -.014, -2.);
        label(dimmers, x, .010, x < 0 ? "RED" : "U.V.");
    }
    pin(dimmers, -.049, -.033);
    pin(dimmers, .049, -.033);
    casting(texturePlate, dimmers, .059, .040, .032, .008);

    // Cream first-aid case with a snap on the hinged flap (fig. 3, 61).
    Mount kit{{.307, -.343, .922}, -north, zenith};
    plate({leather, 6}, kit.offset(0, -.004, .008), .010, .019, .004);
    button(brass, kit.offset(0., -.013, .008), .0045, .003);
    pin(kit, -.059, -.031);
    pin(kit, .059, -.031);
    casting({leather, 4}, kit.offset(0, .019, .005), .071, .024, .006);
    casting({leather, 13}, kit, .073, .045, .046, .010);
}

void Cabin::services() {
    // The pilot's mask joins this elbow. Both ends are fixed hard points,
    // with an independent run to the starboard oxygen equipment.
    Mount oxygenPort{{.275, -.086, .930}, -north, zenith};
    casting(instrument, oxygenPort, .023, .024, .047, .007);
    b.box(seatFrame, {.335, -.086, .920}, {.027, .010, .022});
    button(brass, oxygenPort, .020, .020, 8, .91);
    button(dark, oxygenPort.offset(0., 0., .020), .017, .020, 10);
    button(steel, oxygenPort.offset(0., 0., .040), .018, .007, 10);
    cable({dark, 14},
          std::array{V3{.305, -.076, .922}, V3{.317, -.058, .909}, V3{.325, -.040, .893},
                     V3{.328, -.012, .883}, V3{.329, .053, .878}, V3{.330, .145, .874},
                     V3{.324, .206, .874}, V3{.303, .251, .868}, V3{.260, .276, .859},
                     V3{.242, .304, .855}, V3{.239, .333, .855}},
          .010, 8);
    Mount supply{{.239, .348, .855}, east, zenith};
    b.box(instrument, {.239, .366, .861}, {.018, .018, .037});
    button(brass, supply, .014, .013, 6);
    button(steel, supply.offset(0., 0., .013), .012, .006, 10);
    for (double y : {.024, .181}) {
        b.box(seatFrame, {.344, y, .874}, {.017, .005, .012});
        shaft(alloy, {.329, y - .005, .878}, {.329, y + .005, .878}, .0128, 8);
    }

    // Clipped insulated leads and the manual hydraulic pump below the
    // opposite rail. The looms turn into the bulkhead behind the seat.
    for (double side : {-1., 1.}) {
        b.box(instrument, {side * .351, -.215, .886}, {.011, .010, .022});
        for (int i = 0; i < 3; ++i) {
            double z = .876 + .010 * i;
            cable(i == 1 ? Surface{dark, 14} : Surface{dark},
                  std::array{V3{side * .350, -.207, z}, V3{side * .346, -.249, z},
                             V3{side * .332, -.318, z - .010}, V3{side * .319, -.387, z - .034},
                             V3{side * .310, -.406, z - .065}, V3{side * .308, -.419, z - .123},
                             V3{side * .303, -.474, z - .175}, V3{side * .289, -.593, z - .193}},
                  .0042, 5);
        }
        b.box(seatFrame, {side * .352, -.243, .886}, {.012, .005, .018});
        b.box(seatFrame, {side * .323, -.467, .717}, {.029, .005, .020});
        cockpitBolt(b, {side * .340, -.243, .887}, east * -side);
        cockpitBolt(b, {side * .294, -.467, .713}, east * -side);
    }
    Mount pump{{-.330, -.444, 1.003}, north, zenith};
    casting(panel, pump, .054, .028, .021);
    button(steel, pump, .015, .016);
    shaft(alloy, {-.319, -.444, 1.003}, {-.349, -.171, 1.095}, .0085, 8);
    button(dark, {{-.349, -.179, 1.095}, -east, zenith}, .011, .092, 9);
    pin(pump.offset(0., 0., .016), 0., 0.);
    b.box(seatFrame, {-.361, -.088, 1.095}, {.014, .006, .013});
}

void Cabin::underPanel() {
    // Fig. 2 shows the pedal linkage below the isolated flying panel.
    // Bridge the hangers just beneath the clocks and carry their loads
    // diagonally into the outer frames, leaving an open central tunnel.
    b.box(instrument, {0., .555, .975}, {.168, .012, .012});
    b.box(panel, {0., .559, .959}, {.155, .010, .004});
    Mount latch{{-.079, .540, .964}, east, zenith};
    plate(alloy, latch, .024, .010, .010);
    button(rocker, latch, .008, .015);
    pin(latch, -.017, 0.);
    pin(latch, .017, 0.);
    for (double side : {-1., 1.}) {
        b.box(seatFrame, {side * .258, .454, .735}, {.015, .021, .146});
        shaft(instrument, {side * .155, .554, .971}, {side * .258, .454, .726}, .014, 8);
        shaft(instrument, {side * .256, .467, .632}, {side * .237, .715, .466}, .013);
        cockpitBolt(b, {side * .258, .433, .815}, -north, .005);
        Mount lug{{side * .219, .716, .647}, east, zenith};
        casting(instrument, lug, .038, .046, .005);
        pin(lug, -.029, -.037);
        pin(lug, .029, .037);
        for (int i = 0; i < 3; ++i) {
            double x = (.081 + i * .017) * side;
            cable(i == 0 ? Surface{dark, 14} : Surface{dark},
                  std::array{V3{x, .558, .960}, V3{x, .565, .923}, V3{x + side * .008, .582, .884},
                             V3{x + side * .035, .614, .854}, V3{x + side * .096, .651, .807},
                             V3{side * (.205 + i * .014), .661, .764},
                             V3{side * (.205 + i * .014), .674, .684},
                             V3{side * (.205 + i * .014), .685, .659},
                             V3{side * (.205 + i * .014), .699, .648}},
                  .0055, 6);
            button(brass, lug.offset(side * (i - 1) * .014, 0), .0067, .019, 6);
        }
        b.box(seatFrame, {side * .219, .668, .722}, {.024, .009, .004});
        b.box(instrument, {side * .219, .694, .721}, {.007, .027, .005});
    }
}
} // namespace

void cockpitframe(Builder &b) {
    auto part = b.part, detail = b.detail, occlusion = b.occlusion;
    b.part = b.detail = 0;
    b.occlusion = 1;
    Cabin tub{b};
    // Controls precede the large surfaces behind them for early depth rejection.
    tub.services();
    tub.portShelf();
    tub.starboardShelf();
    tub.walls();
    for (double side : {-1., 1.}) {
        tub.shelves(side);
    }
    tub.underPanel();
    tub.footwells();
    tub.enclosure();
    b.detail = detail;
    b.part = part;
    b.occlusion = occlusion;
}
} // namespace fly::wyvern
