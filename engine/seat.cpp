#include "cockpit.hpp"

namespace fly::wyvern {
namespace {
#include "../shaders/seat_charts.inc"
// Martin-Baker Mk. 2B. The rear frame and pack share the same rake,
// while the raised pan, upper container and face pad have their own axes.
constexpr double rake = .17;

constexpr V3 back(double z) {
    return {0, -.341 - rake * (z - .730), z};
}

void vertex(Builder &b, Finish m, V3 p, V3 n, float u = 0, float v = 0) {
    b.vertices.push_back({pack(p, m), pack(n, b.occlusion), {u, v, b.part, b.detail}});
}

void quad(Builder &b, uint32_t a, uint32_t c, uint32_t d, uint32_t e, bool flip = false) {
    if (flip) {
        std::swap(c, e);
    }
    b.indices.insert(b.indices.end(), {a, c, e, c, d, e});
}

// These short turned parts carry no wrapping chart. Share the seam
// and use the exact derivative of the taper for both ends of a spoke.
void shaft(Builder &b, Finish material, V3 p, V3 q, double r, double endRadius, uint32_t sides) {
    V3 axis = q - p;
    V3 x = unit(cross(axis, std::abs(axis.z) < .92 * fly::length(axis) ? zenith : north));
    V3 y = unit(cross(x, axis));
    V3 slope = axis * ((r - endRadius) / norm2(axis));
    auto base = uint32_t(b.vertices.size());
    for (uint32_t i = 0; i < sides; ++i) {
        double angle = 2 * pi * i / sides;
        V3 spoke = x * std::sin(angle) + y * std::cos(angle);
        V3 n = unit(spoke + slope);
        vertex(b, material, p + spoke * r, n);
        vertex(b, material, q + spoke * endRadius, n);
        uint32_t j = base + 2 * i, k = base + 2 * ((i + 1) % sides);
        quad(b, j, k, k + 1, j + 1);
    }
}

// A face and a rolled rim in one continuous chart, with the blind rear
// resting on sheet metal. Orient the pad from its loaded front face
// and concentrate the samples along the arcs at the four corners.
void pad(Builder &b, V3 front, Axes axes, double w, double h, double depth, double corner,
         int chart) {
    constexpr uint32_t count = 12;

    struct Ring {
        double inset, recess, angle, run;
    };

    constexpr Ring rings[]{{.65, .12, .12, .35},
                           {.16, .40, .80, .914},
                           {0., .86, 1.33, 1.401},
                           {.065, 1.09, 1.83, 1.64},
                           {.04, 0., 1.57, .55}};
    auto centre = uint32_t(b.vertices.size());
    b.detail = chart;
    vertex(b, leather, front, axes.forward);
    for (auto ring : rings) {
        auto base = uint32_t(b.vertices.size());
        for (uint32_t i = 0; i < count; ++i) {
            double theta = .25 * pi * (i - i / 3);
            double a = std::sin(theta), c = std::cos(theta);
            double radius = corner * (1. - ring.inset);
            double x = (i < 6 ? 1 : -1) * (w - corner) + radius * a;
            double z = (i < 3 || i >= 9 ? 1 : -1) * (h - corner) + radius * c;
            double d = ring.recess ? corner * ring.recess : depth;
            V3 n = axes.world(
                {a * std::sin(ring.angle), std::cos(ring.angle), c * std::sin(ring.angle)});
            // The broad contact area has an almost parabolic crown. A
            // radial fan of corner normals would show its diagonals.
            if (base == centre + 1) {
                n = unit(axes.world({.067 * x / w, 1., .067 * z / h}));
            }
            // Unroll the cloth over the radius and down the nearly vertical sides.
            double extra = corner * ring.run - radius + (ring.recess ? 0. : depth);
            vertex(b, leather, front + axes.world({x, -d, z}), n, float(x + a * extra),
                   float(z + c * extra));
            uint32_t j = base + i, k = base + (i + 1) % count;
            if (base == centre + 1) {
                b.indices.insert(b.indices.end(), {centre, j, k});
            } else {
                quad(b, j - count, j, k, k - count);
            }
        }
    }
    b.detail = 0;
}

// Domed solid rivets. The very short sides use shared perimeter normals.
void rivet(Builder &b, V3 p, V3 outward, double r = .0025, uint32_t sides = 6) {
    V3 x = unit(cross(outward, zenith), east), y = cross(outward, x);
    auto centre = uint32_t(b.vertices.size());
    vertex(b, steel, p + outward * (.42 * r), outward);
    for (uint32_t i = 0; i < sides; ++i) {
        double angle = i * (2 * pi / sides);
        V3 v = x * std::cos(angle) + y * std::sin(angle);
        vertex(b, steel, p + v * r, unit(outward + v));
        b.indices.insert(b.indices.end(), {centre, centre + i + 1, centre + 1 + (i + 1) % sides});
    }
}

// Stamped plate profiles in millimetres, seen from starboard.
struct Section {
    double y, z;

    V3 at(double x) const { return {x, .001 * y, .001 * z}; }
};

// Join a pair of pressings, including the actual cut edge of the lock
// slot. Keep a hard crease where the thin wall meets the broad faces.
template <size_t N>
void rim(Builder &b, const Section (&row)[N], double x0, double x1, bool inside = false) {
    auto base = uint32_t(b.vertices.size());
    for (uint32_t i = 0; i < N; ++i) {
        auto before = row[(i + N - 1) % N].at(0), after = row[(i + 1) % N].at(0);
        auto p = row[i].at(0);
        V3 tangent = unit(p - before) + unit(after - p);
        V3 n = unit(cross(tangent, inside ? -east : east));
        vertex(b, seatFrame, row[i].at(x0), n);
        vertex(b, seatFrame, row[i].at(x1), n, 1.f);
        uint32_t j = base + i * 2, k = base + ((i + 1) % N) * 2;
        quad(b, j, k, k + 1, j + 1, inside);
    }
}

void guard(Builder &b, double side) {
    // The slot for the flying control lock widens into a circular
    // opening at each end, A.P. 4272C p. 19.
    constexpr Section contour[]{{-375, 815}, {-366, 762}, {-351, 694}, {-339, 599}, {-322, 546},
                                {-146, 546}, {-35, 546},  {-10, 558},  {9, 621},    {38, 722},
                                {61, 811},   {68, 831},   {70, 847},   {65, 862},   {56, 872},
                                {43, 879},   {27, 882},   {11, 881},   {-176, 845}, {-258, 834}};
    constexpr Section lock[]{{-53, 801}, {-50, 793}, {-46, 790}, {-46, 773}, {-50, 770},
                             {-53, 762}, {-50, 754}, {-41, 750}, {-32, 754}, {-29, 762},
                             {-32, 770}, {-36, 773}, {-36, 790}, {-32, 793}, {-29, 801},
                             {-31, 807}, {-35, 811}, {-41, 813}, {-47, 811}, {-51, 807}};
    static_assert(std::size(contour) == std::size(lock));
    constexpr uint32_t count = std::size(contour);
    constexpr double mid = .201, half = .002;
    auto start = b.vertices.size();
    b.detail = SEAT_EDGE;
    for (double s : {-1., 1.}) {
        auto base = uint32_t(b.vertices.size());
        double x = mid * side + half * s;
        for (uint32_t i = 0; i < count; ++i) {
            vertex(b, seatFrame, lock[i].at(x), east * s);
            vertex(b, seatFrame, contour[i].at(x), east * s, 1.f);
            auto j = base + 2 * i, k = base + 2 * ((i + 1) % count);
            quad(b, j, j + 1, k + 1, k, s < 0);
        }
    }
    rim(b, contour, mid * side - half, mid * side + half);
    rim(b, lock, mid * side - half, mid * side + half, true);
    b.detail = 0;
    std::array<V3, 10> lip;
    for (size_t i = 0; i < lip.size(); ++i) {
        lip[i] = contour[(i + 11) % count].at(mid * side);
    }
    b.sweep(instrument, lip, east, .004, .0036, 6);
    // Lap webbing swivels on this eye just inboard of the guard.
    V3 out = east * side;
    shaft(b, steel, {.182 * side, -.225, .818}, {.204 * side, -.225, .818}, .007, .007, 8);
    cockpitBolt(b, {.204 * side, -.225, .818}, out, .008);
    rivet(b, {.182 * side, -.225, .818}, -out, .007);
    for (int i : {10, 13, 16, 18}) {
        auto p = contour[i].at(.203 * side);
        rivet(b, p - zenith * .016 - north * .007, out);
    }
    // The upper mouth opens slightly to accommodate the moving thighs.
    // Roll the complete pressing about its lower fold, keeping the
    // through-slot, lip and swivel coaxial with their mounting points.
    V3 fold{mid * side, 0, .546};
    Axes flare = orientation(0, 0, .028 * side);
    for (size_t i = start; i < b.vertices.size(); ++i) {
        auto &v = b.vertices[i];
        v.point = pack(fold + flare.world(v.point.xyz() - fold), v.point.w);
        v.normal = pack(flare.world(v.normal.xyz()), v.normal.w);
    }
}

void bucket(Builder &b, Axes frame) {
    // The K dinghy pack, Type J and rolled pocket over the oxygen bottle are
    // distinct pieces. Mod 174 removed the telescoping footrests.
    pad(b, {0, -.183, .730}, {east, zenith, -north}, .198, .189, .135, .032, SEAT_DINGHY);
    pad(b, {0, .009, .662}, {}, .184, .048, .052, .024, SEAT_POCKET);
    b.box(seatFrame, {0, -.164, .591}, {.202, .172, .045});
    b.box(seatFrame, {0, -.372, .686}, {.200, .026, .153}, frame);
    for (double s : {-1., 1.}) {
        guard(b, s);
        // Straps wrap around the front roll and return under the pan.
        b.detail = SEAT_TIE;
        std::array tie{
            V3{.131 * s, -.075, .721},  V3{.131 * s, -.050, .727}, V3{.131 * s, -.019, .730},
            V3{.131 * s, -.010, .7285}, V3{.131 * s, .004, .7195}, V3{.131 * s, .010, .704},
            V3{.131 * s, .012, .681},   V3{.131 * s, .012, .616},  V3{.131 * s, .009, .591}};
        auto before = b.vertices.size();
        b.sweep(leather, tie, north, .015, .002, 8, true);
        for (size_t i = before; i < b.vertices.size(); ++i) {
            b.vertices[i].param.x = b.vertices[i].point.x - float(.131 * s);
        }
        b.detail = 0;
        b.box(instrument, {.131 * s, .010, .594}, {.017, .003, .008});
        rivet(b, {.131 * s, .013, .594}, north, .0045);
        V3 hinge{.191 * s, -.361, .529};
        shaft(b, instrument, hinge, {.179 * s, -.238, .557}, .014, .012, 8);
        shaft(b, steel, hinge, {.204 * s, -.361, .529}, .020, .019, 8);
        cockpitBolt(b, {.204 * s, -.361, .529}, s * east, .0188);
    }
    // Both operating levers and the sheathed release cable sit outboard
    // of the starboard pressing, close to the side console.
    shaft(b, instrument, {.212, -.360, .522}, {.214, -.029, .719}, .008, .0045, 7);
    shaft(b, steel, {.214, -.031, .718}, {.214, -.015, .728}, .0055, .0055, 7);
    shaft(b, rocker, {.214, -.018, .726}, {.214, .062, .775}, .0055, .006, 8);
    cockpitBolt(b, {.214, .062, .775}, {0, .85, .53}, .006);
    shaft(b, steel, {.210, .031, .830}, {.216, .031, .830}, .012, .012, 8);
    cockpitBolt(b, {.216, .031, .830}, east, .012);
    shaft(b, instrument, {.216, .031, .831}, {.219, .019, .864}, .005, .0055, 7);
    shaft(b, rocker, {.219, .019, .864}, {.219, -.005, .872}, .007, .007, 8);
    rivet(b, {.219, .019, .864}, unit({0, .95, -.31}), .007);
    cockpitBolt(b, {.219, -.005, .872}, {0, -.95, .31}, .007);
    std::array cable{V3{.215, .028, .830},  V3{.215, .008, .783},  V3{.215, -.037, .742},
                     V3{.215, -.088, .717}, V3{.215, -.150, .710}, V3{.215, -.241, .729},
                     V3{.215, -.341, .801}, V3{.181, -.414, .950}, V3{.140, -.507, 1.190},
                     V3{.112, -.539, 1.339}};
    b.sweep(dark, cable, east, .0035, .0035, 6);
}

void parachute(Builder &b, Axes frame) {
    // The unloaded lower pad fills the angle at the base of the 8A
    // pack. Both terminate in the same inclined contact plane.
    pad(b, back(.802), frame, .164, .086, .110, .023, SEAT_LUMBAR);
    pad(b, back(1.104), frame, .165, .227, .085, .027, SEAT_PACK);
    // Bound flap and the central pocket over the withdrawal line.
    b.detail = 13;
    b.box(leather, back(1.277) - frame.forward * .001, {.050, .006, .040}, frame);
    // Follow the cross-section with one continuous band. Each end
    // returns inboard through the retaining clip beside the backplate.
    b.detail = 15;
    std::array<V3, 12> band;
    constexpr double stations[][2]{{.169, -.096}, {.176, -.085}, {.176, -.020},
                                   {.167, -.004}, {.149, .003},  {.046, .008}};
    for (size_t i = 0; i < std::size(stations); ++i) {
        auto [x, y] = stations[i];
        band[i] = back(1.246) + frame.world({-x, y, 0});
        band[band.size() - 1 - i] = back(1.246) + frame.world({x, y, 0});
    }
    b.sweep(leather, band, east, .009, .0025, 8, true);
    b.detail = 0;
    rivet(b, back(1.263) + frame.forward * .005, frame.forward, .005);
    b.box(seatFrame, back(1.102) - frame.forward * .084, {.171, .006, .246}, frame);
    for (double s : {-1., 1.}) {
        b.box(seatFrame, back(1.105) - frame.forward * .060 + east * (s * .169), {.004, .042, .244},
              frame);
        b.box(instrument, back(1.246) - frame.forward * .093 + east * (s * .168),
              {.011, .005, .012}, frame);
        // Telescoping radius arms and roller across both shoulder loops.
        V3 shackle{.108 * s, -.439, 1.328};
        b.box(instrument, {.108 * s, -.530, 1.346}, {.011, .052, .016}, frame);
        shaft(b, steel, shackle, {.108 * s, -.492, 1.340}, .008, .009, 8);
        cockpitBolt(b, {.172 * s, -.439, 1.328}, east * s, .008);
        for (double z : {.947, 1.026, 1.105, 1.184, 1.263}) {
            rivet(b, back(z) + V3{.173 * s, -.034, 0}, east * s);
        }
    }
    // The upper tube is continuous between the shoulder shackles.
    // The apron runs behind it from the headbox to the container.
    shaft(b, steel, {-.172, -.439, 1.328}, {.172, -.439, 1.328}, .008, .008, 8);
    b.box(leather, {0, -.491, 1.353}, {.087, .016, .047}, frame);
    shaft(b, instrument, {-.118, -.542, 1.342}, {.118, -.542, 1.342}, .007, .007, 8);
    shaft(b, rocker, {-.139, -.421, 1.338}, {-.139, -.461, 1.317}, .011, .011, 8);
}

void guide(Builder &b, Axes frame) {
    // Eight lightening holes through the aft web of the single guide.
    // Labelled clearly in A.P. 4288N, Vol. 1, Sect. 6, Ch. 3, Fig. 1.
    constexpr int outline[8][2]{{0, 1},  {1, 1},   {1, 0},  {1, -1},
                                {0, -1}, {-1, -1}, {-1, 0}, {-1, 1}};
    for (int i = 0; i < 8; ++i) {
        V3 p = back(.526 + .132 * i) - .168 * north;
        auto base = uint32_t(b.vertices.size());
        for (uint32_t j = 0; j < 8; ++j) {
            double x = outline[j][0], z = outline[j][1];
            V3 radial = unit(east * x + frame.up * z);
            V3 edge = p + .040 * radial;
            V3 corner = p + east * (.075 * x) + frame.up * (.066 * z / frame.up.z);
            vertex(b, seatFrame, corner, -frame.forward);
            vertex(b, seatFrame, edge, unit(-frame.forward - .65 * radial));
            vertex(b, seatFrame, edge + .009 * frame.forward, -radial);
            auto u = base + j * 3, v = base + ((j + 1) % 8) * 3;
            quad(b, u + 1, u, v, v + 1, true);
            quad(b, u + 1, v + 1, v + 2, u + 2, true);
        }
    }
    shaft(b, instrument, back(.386) - north * .130, back(1.462) - north * .130, .027, .027, 10);
    b.box(seatFrame, back(.422) - north * .130, {.075, .037, .044}, frame);
    b.box(instrument, back(1.515) - north * .130, {.083, .038, .007}, frame);
    shaft(b, steel, {-.211, -.361, .529}, {.216, -.361, .529}, .012, .012, 8);
    rivet(b, {-.211, -.361, .529}, -east, .012);
    rivet(b, {.216, -.361, .529}, east, .012);
    for (double s : {-1., 1.}) {
        V3 side = east * s;
        b.box(instrument, back(.980) - north * .129 + side * .078, {.009, .039, .543}, frame);
        b.box(steel, back(.980) - north * .106 + side * .087, {.002, .007, .529}, frame);
        for (double z : {.546, .747}) {
            V3 p = back(z) - north * .121;
            shaft(b, dark, p + side * .085, p + side * .101, .030, .030, 8);
            rivet(b, p + side * .101, side, .029);
        }
        // Pivot at the transverse shaft, then the balance spring and
        // the attachment to the bulkhead just below the rear deck.
        shaft(b, instrument, {.124 * s, -.361, .529}, {.124 * s, -.446, .878}, .018, .015, 8);
        shaft(b, steel, {.124 * s, -.446, .878}, {.124 * s, -.498, 1.107}, .009, .009, 7);
        b.box(instrument, {.094 * s, -.539, 1.027}, {.041, .052, .021});
        b.box(instrument, {.065 * s, -.439, .342}, {.023, .040, .050});
    }
}

// Shallow overlaps along the four folded top flaps. These are geometry,
// so the seam catches grazing light on the aft view through the hood.
void lid(Builder &b) {
    Axes a = orientation(0, std::atan(.125));
    V3 crown{0, -.530, 1.585};
    pad(b, crown, {east, a.up, -a.forward}, .097, .081, .023, .011, SEAT_COVER);
    b.detail = 15;
    for (double x : {-1., 1.}) {
        for (double y : {-1., 1.}) {
            V3 end = a.world({.084 * x, .075 * y, -.003});
            V3 right = unit(cross(end, a.up));
            b.patch(leather, 2, 1, [&](double u, double v) {
                double d = 2 * u - 1;
                return crown + end * v + right * (d * .0035) + a.up * (.002 - .0024 * d * d);
            });
        }
    }
    b.detail = 0;
    std::array shackle{V3{-.025, -.587, 1.556}, V3{-.025, -.599, 1.588}, V3{-.018, -.600, 1.598},
                       V3{.018, -.600, 1.598},  V3{.025, -.599, 1.588},  V3{.025, -.587, 1.556}};
    b.sweep(instrument, shackle, north, .007, .005, 6, true);
    shaft(b, steel, {-.030, -.596, 1.580}, {.030, -.596, 1.580}, .005, .005, 6);
    // Bound lifting line, eye and the retaining tabs at the edge of
    // the four flaps. The rear shackle remains clear of the hood.
    std::array line{V3{-.106, -.495, 1.562}, V3{-.096, -.500, 1.586}, V3{-.071, -.513, 1.590},
                    V3{-.006, -.530, 1.589}, V3{.016, -.556, 1.588},  V3{.004, -.591, 1.601},
                    V3{-.006, -.609, 1.588}, V3{-.010, -.590, 1.576}};
    b.detail = 13;
    b.sweep(leather, line, zenith, .004, .004, 6);
    b.detail = 0;
    cockpitBolt(b, crown, a.up, .011);
    for (double s : {-1., 1.}) {
        V3 p = crown + east * (s * .106) - a.up * .011;
        shaft(b, instrument, p - a.forward * .079, p + a.forward * .079, .006, .006, 12);
        rivet(b, p - a.forward * .079, -a.forward, .006);
        rivet(b, p + a.forward * .079, a.forward, .006, 14);
        for (double y : {-.048, 0., .048}) {
            V3 tab = p + a.forward * y - a.up * .010;
            b.box(seatFrame, tab, {.003, .009, .011}, a);
            rivet(b, tab + east * (s * .003), east * s);
        }
    }
}

void warningPlate(Builder &b, double s) {
    // A.P. 4288N §6 Ch. 3 Fig. 7. Both lines of the main warning
    // are legible, with a rule directly below the large word.
    Axes a = orientation(0, std::atan(.17));
    V3 centre{.106 * s, -.521, 1.519};
    V3 surface = centre + east * (.001 * s);
    b.box(instrument, centre, {.001, .048, .020}, a);
    cockpitLabel(b, surface + .007 * a.up, a.forward * s, a.up, .011, "DANGER");
    cockpitLabel(b, surface - .010 * a.up, a.forward * s, a.up, .0046, "DO NOT PULL RED HANDLE");
    b.detail = 4;
    b.patch(seatFrame, 1, 1, [&](double u, double v) {
        return surface + east * (.00015 * s) + a.forward * ((u - .5) * .052 * s) +
               a.up * (-.001 + .0009 * v);
    });
    b.detail = 0;
    for (double y : {-.043, .043}) {
        for (double z : {-.015, .015}) {
            rivet(b, surface + a.world({0, y, z}), east * s, .0018);
        }
    }
}

// Starboard time-release casting. The rounded crown, inset cover,
// projecting lower plunger and diagonal static line have separate profiles.
void barostat(Builder &b) {
    constexpr Section outline[]{{-655, 1521}, {-604, 1378}, {-560, 1387}, {-565, 1430},
                                {-577, 1460}, {-588, 1494}, {-602, 1536}, {-614, 1547},
                                {-630, 1550}, {-644, 1545}};
    rim(b, outline, .098, .132);
    for (double s : {-1., 1.}) {
        double x = s > 0 ? .132 : .098;
        auto centre = uint32_t(b.vertices.size());
        vertex(b, instrument, {x, -.607, 1.475}, east * s);
        constexpr uint32_t count = std::size(outline);
        for (uint32_t i = 0; i < count; ++i) {
            vertex(b, instrument, outline[s > 0 ? i : count - 1 - i].at(x), east * s);
            b.indices.insert(b.indices.end(),
                             {centre, centre + i + 1, centre + 1 + (i + 1) % count});
        }
    }
    Axes a = orientation(0, std::atan(.33));
    V3 dial{.133, -.606, 1.461};
    shaft(b, seatFrame, {.119, -.613, 1.502}, {.119, -.555, 1.335}, .008, .008, 8);
    shaft(b, steel, dial - east * .004, dial + east * .003, .016, .015, 8);
    cockpitBolt(b, dial + east * .003, east, .015);
    for (double x : {-.011, .011}) {
        for (double h : {.028, .051, .069}) {
            V3 p = dial + a.world({-.001, x, h});
            rivet(b, p, east, .003);
        }
    }
    for (double z : {1.412, 1.432}) {
        rivet(b, {.132, -.584 - .245 * (z - 1.42), z}, east, .003);
    }
    std::array line{V3{.120, -.559, 1.358}, V3{.119, -.556, 1.327}, V3{.099, -.561, 1.306},
                    V3{.090, -.571, 1.287}, V3{.083, -.578, 1.270}};
    b.sweep(steel, line, east, .003, .003, 5);
    shaft(b, steel, {.078, -.578, 1.270}, {.094, -.578, 1.270}, .009, .009, 7);
    rivet(b, {.094, -.578, 1.270}, east, .009);
}

// Orthogonal sections of the leather cover in millimetres. Each row gives
// the distance from the centreline, recess from the nominal face and run
// along the hide. The extra samples at 62 mm describe a pressed seam.
struct Cover {
    double offset, recess, run;
};

constexpr Cover width[]{{0, 1.3, 0},       {18, .1, 18},      {36, .5, 36},     {50, 1.9, 50.1},
                        {57, 3.8, 57.4},   {60.5, 5.2, 61.2}, {62, 6.6, 63.2},  {63.4, 5.5, 65},
                        {68, 5.3, 69.6},   {77, 6.8, 78.7},   {85, 10.1, 87.4}, {91, 15.2, 95.3},
                        {94, 20.1, 101.1}, {96, 26.8, 108.1}};
constexpr Cover height[]{{0, 0, 0},        {16, .14, 16},   {33, .76, 33}, {46, 1.8, 46.1},
                         {56, 3.6, 56.2},  {64, 5.4, 64.4}, {70, 8.2, 71}, {75, 12.4, 77.5},
                         {79, 18.1, 84.5}, {81.5, 26.2, 93}};

void headPad(Builder &b) {
    constexpr int w = std::size(width) - 1, h = std::size(height) - 1;
    constexpr int pitch = 2 * w + 1;
    auto first = uint32_t(b.vertices.size());
    b.detail = SEAT_PAD;
    // The head compresses the middle of the pad. Both ends roll into
    // a deeper, narrower side wall with small gathers at the return.
    for (int j = -h; j <= h; ++j) {
        auto [z, dz, v] = height[std::abs(j)];
        double q = (j < 0 ? -z : z) / height[h].offset, q2 = q * q;
        for (int i = -w; i <= w; ++i) {
            auto [x, dx, u] = width[std::abs(i)];
            double p = (i < 0 ? -x : x) / width[w].offset, p2 = p * p;
            double tuck = p2 * q2;
            double d = dx + dz - dx * dz / 42. + tuck * .95 * std::sin(15 * p + 10 * q);
            V3 pt = {.001 * (i < 0 ? -x : x) * (1. - .094 * q2 * q2), -.392 - .001 * d,
                     1.490 + .001 * (j < 0 ? -z : z) * (1. - .071 * p2 * p2)};
            vertex(b, leather, pt, north, float(.001 * (i < 0 ? -u : u)),
                   float(.001 * (j < 0 ? -v : v)));
        }
    }
    // Neighbouring teeth of the pressed seam need equal angular weight
    // independently of the adjacent panel's sample density.
    auto at = [&b, first](int i, int j) { return b.vertices[first + j * pitch + i].point.xyz(); };
    for (int j = 0; j <= 2 * h; ++j) {
        for (int i = 0; i <= 2 * w; ++i) {
            V3 p = at(i, j);
            V3 x = unit(p - at(std::max(i - 1, 0), j), north) +
                   unit(at(std::min(i + 1, 2 * w), j) - p, -north);
            V3 z = unit(p - at(i, std::max(j - 1, 0)), north) +
                   unit(at(i, std::min(j + 1, 2 * h)) - p, -north);
            b.vertices[first + j * pitch + i].normal = pack(unit(cross(z, x)), b.occlusion);
        }
    }
    b.grid(first, 2 * w, 2 * h, true);

    // One closed gusset. Carry length around the four sides and length
    // from the join over the welt, also used by the stitch pattern.
    constexpr int count = 4 * (w + h);
    auto border = [&](int i) {
        i %= count;
        if (i < 2 * w) {
            return at(i, 2 * h);
        }
        i -= 2 * w;
        if (i < 2 * h) {
            return at(2 * w, 2 * h - i);
        }
        i -= 2 * h;
        if (i < 2 * w) {
            return at(2 * w - i, 0);
        }
        return at(0, i - 2 * w);
    };
    b.detail = SEAT_GUSSET;
    first = uint32_t(b.vertices.size());
    constexpr double turn[][3] = {{0., 0., .04},
                                  {.0012, .0014, -.54},
                                  {.0031, .0015, .32},
                                  {.0045, .0001, .62},
                                  {-1., -.001, .08}};
    double run = 0.;
    for (int i = 0; i <= count; ++i) {
        V3 p = border(i), q = border(i + count - 1);
        V3 tangent = unit(p - q) + unit(border(i + 1) - p);
        V3 n = unit(cross(tangent, north));
        if (i) {
            run += fly::length(p - q);
        }
        double depth = std::max(.006, p.y + .432 + .14 * (p.z - 1.398));
        for (auto &row : turn) {
            double t = row[0] < 0. ? depth : row[0];
            vertex(b, leather, p - t * north + row[1] * n, unit(n - row[2] * north), float(t),
                   float(run));
        }
    }
    b.grid(first, std::size(turn) - 1, count, false);
    b.detail = 0;
}

// The screened opening uses paired pivot brackets. Recess each axle
// into the annular washer and carry the outer strap around the corner.
void eyeMount(Builder &b, double side) {
    constexpr uint32_t count = 22;
    constexpr double washer[][4]{{.0067, -.004, 1, 0},
                                 {.0067, 0, 1, .4},
                                 {.0061, .0006, .4, 1},
                                 {.0044, .0006, -.3, 1},
                                 {.0042, .0002, -1, .3}};
    V3 pin{.090 * side, -.406, 1.562};
    auto base = uint32_t(b.vertices.size());
    for (auto &row : washer) {
        for (uint32_t i = 0; i < count; ++i) {
            double t = 2 * pi * double(i) / count;
            V3 d{std::sin(t), 0, std::cos(t)};
            vertex(b, steel, pin + d * row[0] + north * row[1], unit(d * row[2] + north * row[3]));
            if (&row != &washer[0]) {
                uint32_t j = base + i, k = base + (i + 1) % count;
                quad(b, j - count, k - count, k, j);
            }
        }
        base += count;
    }
    shaft(b, instrument, pin - .044 * north, pin + .001 * north, .0046, .0048, 12);
    cockpitBolt(b, pin + .001 * north, north, .0052);
    // Upper strap with a rolled edge under the retaining sleeve.
    std::array strap{pin - .032 * north + .023 * zenith, pin - .016 * north + .023 * zenith,
                     pin - .010 * north + .021 * zenith, pin - .006 * north + .017 * zenith,
                     pin - .005 * north + .008 * zenith, pin - .005 * north - .002 * zenith};
    b.sweep(instrument, strap, north, .0075, .0029, 8, true);
    auto point = [&](double x, double y, double z) { return pin + V3{x * side, y, z}; };
    std::array retainer{point(.001, -.012, 0),     point(.008, -.012, -.003),
                        point(.013, -.012, -.008), point(.015, -.017, -.011),
                        point(.017, -.028, -.014), point(.017, -.045, -.013),
                        point(.017, -.054, -.008), point(.015, -.057, -.005)};
    b.sweep(steel, retainer, zenith, .0017, .0017, 6);
    rivet(b, point(.015, -.057, -.005), side * east, .0037, 8);
}

// Rolled leading edge of the screen restraining plate and central eye
// for the removable pin. The eye is empty during flight.
void keeper(Builder &b) {
    constexpr Section lip[]{{-453, 1590},     {-416, 1590},   {-414, 1590.6}, {-413, 1592.6},
                            {-413.6, 1594.7}, {-415, 1595.6}, {-453, 1595.6}};
    b.detail = SEAT_EDGE;
    rim(b, lip, -.086, .086);
    b.detail = 0;
    for (double s : {-1., 1.}) {
        auto first = uint32_t(b.vertices.size());
        for (uint32_t i = 0; i < std::size(lip); ++i) {
            vertex(b, instrument, lip[i].at(s * .086), east * s);
            if (i >= 2) {
                b.indices.insert(b.indices.end(), {first, first + i - (s > 0 ? 1u : 0u),
                                                   first + i - (s > 0 ? 0u : 1u)});
            }
        }
        rivet(b, {.064 * s, -.424, 1.5956}, zenith, .004, 9);
    }
    V3 centre{0, -.415, 1.600};
    constexpr uint32_t count = 14;
    auto first = uint32_t(b.vertices.size());
    b.detail = SEAT_EDGE;
    for (uint32_t i = 0; i < count; ++i) {
        double t = i * (2 * pi / count);
        V3 r{std::sin(t), 0, std::cos(t)};
        for (int j = 0; j < 4; ++j) {
            double s = j < 2 ? 1. : -1.;
            double k = j == 0 || j == 3 ? -1. : 1.;
            V3 p = centre + r * (k > 0 ? .008 : .0034) + north * (s * .003);
            vertex(b, seatFrame, p, unit(north * s + r * (k * .43)), k > 0 ? 1.f : 0.f);
            uint32_t a = first + 4 * i, c = first + 4 * ((i + 1) % count);
            quad(b, a + j, a + (j + 1) % 4, c + (j + 1) % 4, c + j);
        }
    }
    b.detail = 0;
    b.box(instrument, centre - .005 * north - .006 * zenith, {.015, .009, .002});
}

void faceScreen(Builder &b) {
    // Folded canvas enters the slot behind two lugs. Their pins are
    // visible from the front above the side gussets.
    b.detail = SEAT_SCREEN;
    auto first = uint32_t(b.vertices.size());
    constexpr Section folds[]{{-440, 1571}, {-420, 1571}, {-413, 1572}, {-411, 1574}, {-411, 1577},
                              {-413, 1578}, {-416, 1579}, {-412, 1580}, {-410, 1582}, {-410, 1585},
                              {-412, 1587}, {-419, 1589}, {-440, 1590}};
    constexpr size_t count = std::size(folds);
    constexpr double ties[]{-.084, -.082, -.073, -.060, -.042, -.021,
                            0,     .026,  .057,  .073,  .082,  .084};
    for (auto x : ties) {
        double dist = 0.;
        double turn = std::max(0., (std::abs(x) - .073) / .011);
        for (size_t k = 0; k < count; ++k) {
            V3 p = folds[k].at(x);
            V3 before = folds[k ? k - 1 : k].at(x), after = folds[std::min(k + 1, count - 1)].at(x);
            if (k) {
                dist += fly::length(p - before);
            }
            p.y += .00045 * std::sin(102 * x + 84 * dist) - .0025 * turn * turn;
            p.z -= .00055 * std::cos(57 * x + 205 * dist);
            V3 n =
                unit(cross(after - before, east) + east * (.005 * turn * turn * (x < 0 ? -1 : 1)));
            vertex(b, leather, p, n, float(x), float(dist));
        }
    }
    b.grid(first, count - 1, std::size(ties) - 1);
    b.detail = 0;
    keeper(b);
    for (double s : {-1., 1.}) {
        eyeMount(b, s);
    }
    // Single horizontal red face-screen handle. At the ends, the
    // sleeves turn down over metal ferrules. A shallow bow follows the
    // front of the pad. The pin and its plaque are stowed in flight.
    auto handle = [](double t) {
        double a = t * pi;
        return V3{.087 * std::cos(a), -.429 + .040 * std::sin(a), 1.584 - .008 * std::sin(a)};
    };
    b.detail = SEAT_GRIP;
    b.sweep(seatFrame, curve<26>(handle), north, .0065, .0065, 14);
    b.detail = 0;
    for (double s : {-1., 1.}) {
        auto point = [&](double t) {
            auto p = handle(t);
            p.x *= s;
            return p;
        };
        shaft(b, steel, {.087 * s, -.456, 1.584}, {.087 * s, -.422, 1.584}, .009, .008, 14);
        rivet(b, {.087 * s, -.422, 1.584}, north, .008, 14);
        shaft(b, instrument, point(0), point(.082), .0082, .008, 12);
        shaft(b, steel, point(.068), point(.079), .0083, .0082, 12);
        b.detail = 2;
        shaft(b, seatFrame, point(.079), point(.104), .00795, .00720, 16);
        shaft(b, seatFrame, point(.104), point(.106), .00720, .00648, 16);
        b.detail = 0;
    }
}

void headbox(Builder &b) {
    faceScreen(b);
    headPad(b);
    // Tilt the top under the sliding hood. The leather pad projects
    // forward from the riveted shell and has a narrow welt at the rim.
    constexpr Section outline[]{{-619, 1565}, {-584, 1379}, {-423, 1398}, {-449, 1586}};
    for (int i = 0; i < 4; ++i) {
        b.patch(seatFrame, 1, 1, [&](double u, double v) {
            auto p = outline[i].at(.21 * v - .105);
            return p + (outline[(i + 1) % 4].at(p.x) - p) * u;
        });
    }
    for (double s : {-1., 1.}) {
        auto base = uint32_t(b.vertices.size());
        for (auto p : outline) {
            vertex(b, seatFrame, p.at(.105 * s), east * s);
        }
        quad(b, base, base + 1, base + 2, base + 3, s < 0);
        warningPlate(b, s);
        for (double v : {.12, .29, .46, .63, .80, .95}) {
            rivet(b, {.105 * s, -.435 - .026 * v, 1.398 + .188 * v}, east * s);
        }
        std::array guardRail{V3{.104 * s, -.435, 1.407}, V3{.112 * s, -.440, 1.418},
                             V3{.112 * s, -.578, 1.465}, V3{.104 * s, -.587, 1.468}};
        b.sweep(instrument, guardRail, east, .005, .004, 6);
        for (double v : {.12, .29, .46, .63, .80, .95}) {
            rivet(b, {.105 * s, -.445 - .126 * v, 1.401 + .046 * v}, east * s, .0023);
        }
    }
    lid(b);
    // Barostatic time-release housing to starboard, drogue tube to
    // port. Two distinct silhouettes are visible past the head pad.
    Axes angle = orientation(0, std::atan(.245));
    barostat(b);
    shaft(b, instrument, {-.119, -.555, 1.336}, {-.119, -.603, 1.532}, .018, .020, 8);
    shaft(b, steel, {-.119, -.601, 1.522}, {-.119, -.605, 1.539}, .022, .022, 8);
    cockpitBolt(b, {-.119, -.605, 1.539}, angle.up, .0218);
    shaft(b, steel, {-.119, -.554, 1.328}, {-.119, -.561, 1.361}, .020, .020, 8);
    std::array line{V3{-.119, -.557, 1.335}, V3{-.132, -.556, 1.312}, V3{-.134, -.565, 1.278},
                    V3{-.119, -.577, 1.253}, V3{-.079, -.578, 1.259}};
    b.sweep(dark, line, east, .0038, .0038, 6);
    b.box(rocker, {-.181, -.479, 1.239}, {.009, .025, .026}, angle);
    shaft(b, steel, {-.182, -.470, 1.275}, {-.182, -.470, 1.230}, .003, .003, 6);
    cockpitBolt(b, {-.190, -.479, 1.239}, -east, .010);
}
} // namespace

void seatInterior(Builder &b) {
    auto detail = b.detail;
    b.detail = 0;
    Axes frame = orientation(0, std::atan(rake));
    headbox(b);
    parachute(b, frame);
    bucket(b, frame);
    guide(b, frame);
    b.detail = detail;
}
} // namespace fly::wyvern
