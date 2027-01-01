#include "traveler.hpp"
#include "traveler_body.hpp"
#include "traveler_wing.hpp"
#include "fillet.hpp"
#include "read_pack.hpp"
#include <array>
#include <cstring>
#include <span>
#include <string_view>

namespace fly::traveler {
namespace {
#include "../shaders/traveler.inc"

using Profile = std::span<const V3>;

// Triangulated features start as bearings and depths measured from
// one survey station. Apply the inverse intrinsics only at mesh creation.
constexpr V3 station(double u, double v, double depth) {
    return {(u - 960.) * depth / 1575., depth, (540. - v) * depth / 1575.};
}

namespace survey {
#include "traveler_sections.inc"
#include "traveler_pad.inc"

constexpr V3 deck(double u, double v, double z) {
    return station(u, v, z / (1. - dashboardCorrection));
}

constexpr V3 frame(double u, double v, double z) {
    double rake = std::clamp((980. - u) / 840., 0., 1.);
    return station(u, v, z / (1. - bowCorrection - rake * rakeCorrection));
}

constexpr V3 top[]{frame(121, -654, .289),  frame(358, -645, .328),
                   frame(514, -628, .346),  frame(631, -600, .357),
                   frame(761, -561, .365),  frame(934, -539, .371),
                   frame(1210, -543, .389), frame(1740, -606, .4)};
} // namespace survey

V3 spline(Profile line, double t) {
    auto end = int(line.size()) - 1;
    auto i = std::clamp(int(t), 0, end - 1);
    auto a = line[std::max(0, i - 1)], b = line[i], c = line[i + 1], d = line[std::min(end, i + 2)];
    double s = t - i;
    return b +
           ((c - a) + ((2. * a - 5. * b + 4. * c - d) + (3. * (b - c) - a + d) * s) * s) * (.5 * s);
}

// The builder knows all grid and surface adjacencies. Preserve them while
// emitting, without comparing or welding vertices with different shading.
struct Mesh : Geometry {
    Mesh() {
        vertices.reserve(49152);
        indices.reserve(196608);
    }

    void batch() {
        uint32_t first = batches.empty() ? 0 : batches.back().first + batches.back().count;
        if (first == indices.size()) {
            return;
        }
        auto body = datum();
        auto shaft = unit(-body.forward + .115 * body.up);
        V3 lo = vertices[indices[first]].point.xyz(), hi = lo;
        for (size_t i = first; i < indices.size(); ++i) {
            const Vertex &v = vertices[indices[i]];
            V3 p = v.point.xyz(), radius{};
            if (v.point.w >= Powder && v.normal.w == 1) {
                // A full revolution about the sliding shaft bounds every
                // steering angle, including the ends of the arm sweep.
                V3 pivot = v.coordinates.xyz(), d = p - pivot;
                p = pivot + shaft * dot(d, shaft);
                double r = length(cross(d, shaft));
                radius = V3{r, r, r} + .074 * V3{std::abs(shaft.x), std::abs(shaft.y),
                                                 std::abs(shaft.z)};
            } else if (v.point.w >= Powder && v.normal.w == 2) {
                radius = {.064, .064, .064};
            } else if (v.point.w == WingSkin && v.normal.w > 0) {
                // Chord length of the widest swept arc, 30 degrees.
                double r = .518 * std::hypot(v.coordinates.z, v.coordinates.w);
                radius = {r, r, r};
            }
            V3 a = p - radius, b = p + radius;
            lo = {std::min(lo.x, a.x), std::min(lo.y, a.y), std::min(lo.z, a.z)};
            hi = {std::max(hi.x, b.x), std::max(hi.y, b.y), std::max(hi.z, b.z)};
        }
        batches.push_back({first, uint32_t(indices.size()) - first, (lo + hi) * .5, (hi - lo) * .5});
    }

    size_t startOfBlock(size_t count) {
        const auto first = vertices.size();
        if (count > 65536 - first) {
            throw std::length_error("Cabin exceeds 16-bit vertex range");
        }
        return first;
    }

    void face(size_t a, size_t b, size_t c, size_t d) {
        indices.insert(indices.end(), {uint16_t(a), uint16_t(b), uint16_t(c), uint16_t(a),
                                       uint16_t(c), uint16_t(d)});
    }

    void quad(Vertex a, Vertex b, Vertex c, Vertex d) {
        size_t first = startOfBlock(4);
        vertices.insert(vertices.end(), {a, b, c, d});
        face(first, first + 1, first + 2, first + 3);
    }

    template <typename Surface> void parametric(int part, int nx, int ny, Surface surface) {
        auto at = [&](int i, int j) {
            double x = double(i) / nx, y = double(j) / ny;
            V3 p = surface(x, y);
            V3 dx = surface(std::min(1., x + .0001), y) - surface(std::max(0., x - .0001), y);
            V3 dy = surface(x, std::min(1., y + .0001)) - surface(x, std::max(0., y - .0001));
            V3 n = unit(cross(dx, dy));
            return Vertex{pack(p, part), pack(dot(n, p) > 0. ? -n : n), pack({x, y, 0.})};
        };
        const size_t step = nx + 1;
        size_t first = startOfBlock(step * (ny + 1));
        for (int j = 0; j <= ny; ++j) {
            for (int i = 0; i <= nx; ++i) {
                vertices.push_back(at(i, j));
            }
        }
        for (int j = 0; j < ny; ++j) {
            for (int i = 0; i < nx; ++i) {
                auto a = first + j * step + i;
                face(a, a + 1, a + step + 1, a + step);
            }
        }
    }

    void loft(int part, Profile a, Profile b, int divisions = 6, double camber = 0.) {
        parametric(part, (int(a.size()) - 1) * divisions, camber == 0. ? 1 : 6,
                   [&](double u, double v) {
                       auto p = spline(a, u * (a.size() - 1));
                       auto q = spline(b, u * (b.size() - 1));
                       return p + v * (q - p) - north * (4. * v * (1. - v) * camber);
                   });
    }

    void cable(Profile curve, double radius) {
        parametric(Harness, (int(curve.size()) - 1) * 5, 6, [&](double u, double v) {
            auto t = u * (curve.size() - 1);
            auto centre = spline(curve, t);
            auto axis = unit(spline(curve, t + .001) - spline(curve, t - .001));
            auto tangent = unit(cross(axis, north));
            auto other = cross(axis, tangent);
            return centre +
                   radius * (std::cos(v * 2 * pi) * tangent + std::sin(v * 2 * pi) * other);
        });
    }

    // Each face meets its neighbour on the same perimeter. A flat gets
    // a single normal, a turned surface uses the meridian at each vertex.
    // The top ring and the visible end of the stud have different finishes.
    void locknut(Vertex seat, double turn) {
        const auto axis = unit(seat.normal.xyz());
        const auto side = unit(cross(zenith, axis), east);
        const auto up = cross(axis, side);
        const auto centre = seat.point.xyz();
        auto radial = [&](int i, int sides) {
            double a = turn + 2. * pi * (i % sides) / sides;
            return side * std::cos(a) + up * std::sin(a);
        };

        struct Section {
            double r, h;
        };

        auto strip = [&](int sides, Section low, Section high, double reflectance, double gloss) {
            double dr = low.r - high.r, dh = high.h - low.h;
            double rise = sides == 6 ? dr * std::cos(pi / 6) : dr;
            auto at = [&](Section p, V3 dir, V3 meridian) {
                auto n = unit(meridian * dh + axis * rise);
                auto point = centre + .001 * (p.r * dir + p.h * axis);
                return Vertex{pack(point, Fastener), pack(n), {float(reflectance), float(gloss)}};
            };
            for (int i = 0; i < sides; i++) {
                auto a = radial(i, sides), b = radial(i + 1, sides);
                auto flat = unit(a + b);
                auto m = sides == 6 ? flat : a, n = sides == 6 ? flat : b;
                auto p = at(low, a, m), q = at(low, b, n), r = at(high, b, n);
                if (high.r == 0.) {
                    auto first = startOfBlock(3);
                    vertices.insert(vertices.end(), {p, q, r});
                    indices.insert(indices.end(),
                                   {uint16_t(first), uint16_t(first + 1), uint16_t(first + 2)});
                } else {
                    quad(p, q, r, at(high, a, m));
                }
            }
        };
        // Stamp, chamfer, wrench flats, rolled edge and the locking insert.
        strip(18, {4.38, 0}, {4.38, .50}, .33, .84);
        strip(18, {4.38, .50}, {4.12, .73}, .58, .81);
        strip(18, {4.12, .73}, {2.84, .73}, .36, .74);
        strip(6, {3.70, .73}, {3.92, 1.08}, .27, .68);
        strip(6, {3.92, 1.08}, {3.92, 2.25}, .53, .81);
        strip(6, {3.92, 2.25}, {3.25, 2.78}, .54, .82);
        strip(6, {3.25, 2.78}, {2.63, 2.78}, .28, .65);
        strip(18, {2.87, 2.78}, {2.87, 3.98}, .13, .53);
        strip(18, {2.87, 3.98}, {2.56, 4.52}, .16, .62);
        strip(18, {2.56, 4.52}, {1.68, 4.52}, .14, .55);
        strip(18, {1.75, 4.52}, {1.75, 5.47}, .34, .43);
        strip(18, {1.75, 5.47}, {1.51, 5.80}, .59, .70);
        strip(18, {1.51, 5.80}, {0, 5.80}, .68, .46);
    }

    void button(V3 centre, double radius, V3 outward = {}) {
        auto axis = unit(outward, -unit(centre));
        auto side = unit(cross(zenith, axis), east);
        auto up = unit(cross(axis, side));
        parametric(Polished, 24, 7, [&](double x, double y) {
            auto ray = side * std::cos(x * 2 * pi + .8) + up * std::sin(x * 2 * pi + .8);
            double rim = std::max(0., 1. - std::abs(y - .82) * 9.);
            return centre + radius * (y * ray + axis * (.5625 * (1. - y * y) + rim * .115));
        });
    }

    // Rounded stamped and moulded parts, with millimetres on their faces.
    void stock(int part, const Fillet &piece) {
        auto vert = [&](Fillet::Sample s) {
            return Vertex{pack(s.position, part), pack(s.normal), pack(1000. * s.local)};
        };
        piece.surface(
            [&](auto a, auto b, auto c, auto d) { quad(vert(a), vert(b), vert(c), vert(d)); });
    }

    void latch() {
        auto basis = [](V3 along, V3 normal) {
            V3 z = unit(normal), y = unit(cross(z, along));
            return Axes{cross(y, z), y, z};
        };
        const Axes lid = basis({1., .092, .056}, {-.058, .297, .953});
        const V3 base{.185, .465, .216};
        // Broad housing. Its screw, release decal and over-centre catch
        // all follow the actual underside of the cover.
        stock(TopCover, {base + .018 * lid.up, lid, {.063, .073, .018}, .0068});
        V3 head = base + lid.world({-.034, .001, -.00015});
        button(head, .0035, -lid.up);

        const Axes bracket = basis({1., -.056, .155}, {-.079, .23, 1.});
        stock(Backing, {{.180, .523, .198}, bracket, {.064, .006, .0177}, .002});
        stock(Backing, {{.197, .511, .191}, bracket, {.035, .014, .0068}, .0034});
        stock(Catch, {{.197, .519, .179}, bracket, {.0365, .009, .0031}, .002});
        stock(Catch, {{.191, .502, .190}, bracket, {.014, .0038, .0016}, .0012});
        // Rotated lever with a dark thumb piece and red indicator.
        const Axes lever = basis({.32, -.88, .17}, {.03, .14, 1.});
        stock(Indicator, {{.230, .484, .210}, lever, {.016, .010, .008}, .002});
        stock(Lever, {{.242, .488, .198}, lever, {.023, .010, .015}, .0021});
        stock(Lever, {{.231, .503, .192}, lever, {.010, .012, .003}, .0018});
    }

    void panel(Profile lip);
    void wings();
    void starboard();
    void roof(Profile trim);

    // Raised spine of the engine cover and its joint to the windscreen.
    void nose() {
        using survey::crest;
        static constexpr V3 base[]{
            station(145, 1710, .845),  station(397, 1414, .921),  station(703, 1251, .987),
            station(884, 1137, 1.05),  station(1010, 1038, 1.09), station(1169, 993, 1.11),
            station(1330, 965, 1.13),  station(1525, 936, 1.13),  station(1768, 991, 1.09),
            station(1993, 1138, 1.02), station(2210, 1390, .98),  station(2505, 1732, .826)};
        loft(Cowling, crest, base, 6, .019);

        using survey::deck;
        using survey::seam;
        // The survey resolves the crest in front of the radios. The
        // unseen left shoulder also has to clear the top row of bezels.
        auto body = datum();
        V3 eyebrow[]{
            body.world({-.273, .705, -.426}), body.world({-.208, .740, -.342}),
            body.world({-.125, .757, -.312}), body.world({-.018, .771, -.296}),
            body.world({ .104, .787, -.292}), deck(1315, 1064, .496),
            deck(1428, 1040, .503), deck(1576, 1029, .514), deck(1707, 1010, .518),
            deck(1844, 990, .516),  deck(1954, 976, .514),  deck(2080, 975, .511),
            deck(2224, 991, .501),  deck(2457, 1011, .487), deck(2680, 1053, .44),
            deck(2968, 1274, .361)};
        std::array<V3, std::size(seam)> gasket{}, lip{};
        for (size_t i = 0; i < gasket.size(); ++i) {
            gasket[i] = seam[i] - .004 * zenith;
            lip[i] = eyebrow[i] - .005 * zenith - .002 * north;
        }
        loft(CowlGasket, seam, gasket);
        loft(Felt, gasket, eyebrow, 6, .004);
        loft(PanelLip, eyebrow, lip);
        batch();
        panel(lip);
    }

    // A folded edge catches light over a fraction of a millimetre. Use
    // its actual support, so both thickness and reflected light move.
    void bead(V3 a, V3 b, double radius, double finish) {
        V3 axis = unit(b - a), s = unit(cross(axis, north), east), t = cross(axis, s);
        constexpr size_t sides = 10;
        size_t first = startOfBlock(2 * sides);
        for (size_t i = 0; i < sides; ++i) {
            double q = 2 * pi * i / sides;
            V3 n = s * std::cos(q) + t * std::sin(q);
            for (V3 centre : {a, b}) {
                vertices.push_back({pack(centre + radius * n, RolledEdge), pack(n),
                                    {float(finish), 0.f}});
            }
            size_t j = first + i * 2, k = first + (i + 1) % sides * 2;
            face(j, k, k + 1, j + 1);
        }
    }

    // Front surface of the vertical compass. The card sits just below
    // the centreline of its housing and turns about the local face normal.
    void compass() {
        auto tl = station(1678, 78, .683), tr = station(1880, 71, .658);
        auto bl = station(1711, 283, .675), br = station(1919, 276, .650);
        auto at = [&](double u, double v) {
            return (tl + (tr - tl) * u) * (1. - v) + (bl + (br - bl) * u) * v;
        };
        auto back = station(1597, 140, .757) - tl;
        auto align = unit(cross(tr - tl, bl - tl));
        auto casePoint = [&](double u, double v) {
            double curve = .235 * std::sin(pi * u);
            return at(u, v * (1. + curve));
        };
        parametric(CompassCase, 24, 1, casePoint);
        parametric(CompassBase, 24, 1, [&](double u, double v) {
            return at(u, 1. + .235 * std::sin(pi * u) * (1. - .94 * v)) + back * v;
        });
        parametric(CompassSide, 1, 1,
                   [&](double u, double v) { return at(0., .139 + .861 * v) + back * u; });
        parametric(CompassShade, 1, 1,
                   [&](double u, double v) { return at(v * .22, 0.) + back * u; });
        parametric(CompassSide, 1, 1, [&](double u, double v) {
            return at(0., .128 + .856 * v) + .002 * align + back * u * .97;
        });
        bead(tl, bl, .00072, 1.);
        bead(tr, br, .00052, .6);
        bead(tl + back, tl, .00054, .85);
        V3 rearA = at(0., .14) + back, rearB = at(0., 1.) + back;
        bead(rearA, rearB, .00069, .31);
        bead(rearB, bl, .00076, .13);
        bead(rearA, at(0., .14), .00056, .23);
        button(rearA + .048 * (rearB - rearA), .00090);
        button(rearB - .11 * (rearB - rearA), .00085);
        auto centre = station(1787, 199, .667);
        auto right = unit(tr - tl) * .0331;
        auto up = unit(tl - bl) * .0351;
        parametric(CompassFace, 72, 1, [&](double x, double y) {
            return centre + y * (std::cos(x * 2 * pi) * up + std::sin(x * 2 * pi) * right) -
                   .003 * north;
        });
        static constexpr V3 cap[]{station(1591, -10, .567), station(1615, 21, .574),
                                  station(1653, 22, .578),  station(1690, 35, .581),
                                  station(1712, 32, .582),  station(1732, 45, .583),
                                  station(1894, 40, .584),  station(2006, 22, .574)};
        static constexpr V3 top[]{station(1295, -525, .465), station(1596, -574, .474),
                                  station(1915, -585, .463), station(2420, -525, .428)};
        loft(Headliner, cap, top);
        static constexpr V3 socket[]{station(1689, -28, .63), station(1719, 40, .64),
                                     station(1714, 68, .65), station(1692, 81, .66)};
        static constexpr V3 clamp[]{station(1882, -48, .622), station(1862, 41, .63),
                                    station(1856, 66, .64), station(1839, 79, .65)};
        loft(CompassCase, socket, clamp);
        // Rolled upper clamp, retaining wire and the shoulder of its shoe.
        auto bolt = station(1708, 41, .589);
        auto tab = station(1694, 48, .614);
        bead(tab, bolt, .00110, 1.);
        bead(bolt, station(1723, 43, .604), .00112, .70);
        bead(tab, station(1714, 53, .641), .00110, .25);
        auto rightFoot = station(1891, 42, .617);
        bead(rightFoot, station(1878, 73, .660), .00066, .045);
        bead(station(1856, 45, .62), rightFoot, .00085, .42);
        static constexpr V3 foot[]{station(1705, 315, .715), station(1735, 322, .701),
                                   station(1808, 320, .675), station(1871, 306, .664)};
        static constexpr V3 lip[]{station(1711, 350, .722), station(1734, 354, .708),
                                  station(1805, 335, .681), station(1873, 311, .662)};
        loft(CompassBase, foot, lip, 4, .008);
        parametric(CompassBase, 1, 6, [&](double u, double v) {
            return foot[0] + (lip[0] - foot[0]) * v - north * (4. * v * (1. - v) * .008 * u);
        });
        bead(foot[0], lip[0], .00073, .23);
        bead(lip[0], lip[1], .00052, .19);
        button(station(1839, 316, .646), .0018);
    }

    void receiver() {
        using survey::deck;
        static constexpr V3 shell[]{deck(1745, 886, .718), deck(1730, 896, .715),
                                    deck(1733, 933, .624), deck(1746, 946, .598),
                                    deck(1769, 950, .578), deck(1840, 939, .587)};
        static constexpr V3 collar[]{deck(1834, 886, .59),  deck(1822, 897, .58),
                                     deck(1823, 932, .573), deck(1831, 951, .555),
                                     deck(1841, 955, .546), deck(1935, 951, .552)};
        static constexpr V3 bottom[]{deck(2048, 875, .631), deck(2046, 883, .63),
                                     deck(2044, 903, .623), deck(2042, 938, .618),
                                     deck(2046, 941, .615), deck(2062, 951, .618)};
        static constexpr V3 cushion[]{deck(1734, 940, .605), deck(1818, 946, .573),
                                      deck(2059, 930, .6)};
        static constexpr V3 foot[]{deck(1744, 947, .602), deck(1827, 956, .555),
                                   deck(2070, 961, .529)};
        loft(ReceiverPad, cushion, foot);
        loft(ReceiverSide, shell, collar);
        loft(ReceiverFace, collar, bottom);
        static constexpr V3 back[]{deck(1743, 888, .717), deck(1808, 881, .723),
                                   deck(1909, 878, .699), deck(2025, 879, .689)};
        static constexpr V3 crown[]{deck(1746, 889, .714), deck(1834, 899, .562),
                                    deck(1942, 895, .578), deck(2046, 879, .629)};
        loft(ReceiverTop, back, crown);
        // A sleeved aerial and a strain relief on the power lead.
        auto start = deck(1884, 884, .693), end = deck(1866, 781, .706);
        auto span = end - start;
        auto across = unit(cross(span, north)), reacross = unit(cross(span, across));
        parametric(Aerial, 16, 16, [&](double u, double v) {
            double radius = .00625 * (v < .04 ? 1.32 : v >= 1. ? .79 : 1.);
            return start + span * v +
                   (across * std::sin(u * 2 * pi) + reacross * std::cos(u * 2 * pi)) * radius;
        });
        static constexpr V3 cord[]{deck(1773, 944, .581), deck(1700, 939, .614),
                                   deck(1688, 931, .626), deck(1705, 919, .637),
                                   deck(1754, 920, .627), deck(1789, 941, .584),
                                   deck(1819, 955, .552), deck(1887, 966, .639)};
        cable(cord, .00092);
        cable(Profile(cord).subspan(3, 3), .00191);
    }

    // The liner is a single sheet. Its perimeter shares the exact samples
    // of the flange, side return and padding. Keep the four bolt seats on
    // this same surface when triangulation or calibration changes.
    void liner() {
        auto bytes = readPack("assets/kerrville.shell.zst", 1u << 20);

        struct Layout {
            char key[4];
            uint32_t count, faces, seats;
        };

        struct Point {
            float x, y, z, nx, ny, nz, pad, across;
        };

        static_assert(sizeof(Layout) == 16 && sizeof(Point) == 32);
        Layout layout{};
        if (bytes.size() >= sizeof(layout)) {
            std::memcpy(&layout, bytes.data(), sizeof(layout));
        }
        size_t length = sizeof(layout) + size_t(layout.count) * sizeof(Point);
        if (std::memcmp(layout.key, "EFR1", 4) || layout.count > 65535 ||
            layout.seats > layout.count || layout.count - layout.seats < 4 || !layout.faces ||
            length + size_t(layout.faces) * 3 * sizeof(uint16_t) != bytes.size()) {
            throw std::runtime_error("Invalid cabin header");
        }
        std::vector<Vertex> table(layout.count);
        for (size_t i = 0; i < table.size(); ++i) {
            Point p;
            std::memcpy(&p, bytes.data() + sizeof(layout) + i * sizeof(p), sizeof(p));
            V3 pos{p.x, p.y, p.z}, n{p.nx, p.ny, p.nz};
            if (!(norm2(pos) < 4. && p.y > 0. && std::abs(norm2(n) - 1.) < .001 && p.pad >= 0. &&
                  p.pad < 2. && p.across >= 0. && p.across <= 1.)) {
                throw std::runtime_error("Invalid liner vertex");
            }
            table[i] = {pack(pos, FrameLiner), pack(n), {p.pad, p.across}};
        }
        constexpr double angle[]{.38, .25, -.28, .44};
        for (auto &v : table) {
            double near = .05 * .05;
            for (size_t j = 0; j < std::size(angle); j++) {
                near = std::min(near, norm2(v.point.xyz() - table[layout.seats + j].point.xyz()));
            }
            v.coordinates.z = float(std::sqrt(near));
        }
        auto first = startOfBlock(table.size());
        vertices.insert(vertices.end(), table.begin(), table.end());
        for (size_t i = length; i < bytes.size(); i += 2) {
            uint16_t index;
            std::memcpy(&index, bytes.data() + i, sizeof(index));
            if (index >= table.size()) {
                throw std::runtime_error("Invalid liner face");
            }
            indices.push_back(uint16_t(first + index));
        }
        for (size_t i = 0; i < std::size(angle); ++i) {
            const auto &seat = table[layout.seats + i];
            locknut(seat, angle[i]);
        }
    }

    // The gasket can see daylight scattered through the adjacent clear
    // sheet. Keep each vertex tied to the same station on that edge.
    void arch(Profile a, Profile b) {
        size_t first = vertices.size();
        loft(Gasket, a, b, 5, .004);
        for (size_t index = first; index < vertices.size(); ++index) {
            auto &v = vertices[index];
            auto edge = spline(a, v.coordinates.x * (a.size() - 1));
            v.normal.w = float(edge.x);
            v.coordinates.z = float(edge.y);
            v.coordinates.w = float(edge.z);
        }
    }

    void bow() {
        // Inner edge, retaining flange and moulding around the side light.
        using survey::flange;
        using survey::seal;
        using survey::trim;
        static_assert(std::size(seal) == std::size(flange) && std::size(flange) == std::size(trim));
        arch(seal, flange);
        liner();
        using survey::side;
        // A folded seal overlaps the clear sheet. Its edge turns with the
        // surveyed side opening and terminates under both end mouldings.
        V3 pane = unit(cross(side[11] - side[6], side[6] - side[2]));
        auto lip = std::to_array(side);
        for (size_t i = 1; i + 1 < lip.size(); ++i) {
            V3 tangent = side[i + 1] - side[i - 1];
            double width = .0015 * std::clamp((side[i].z - .038) / .032, 0., 1.);
            lip[i] = side[i] + width * unit(cross(tangent, pane));
        }
        loft(Reveal, lip, Profile(trim).first(lip.size()), 5, .001);
        using survey::frame;
        using survey::pad;
        using survey::top;
        std::array<V3, std::size(pad)> edge{}, recess{};
        for (size_t i = 0; i < edge.size(); i++) {
            auto outward =
                unit(cross(pad[std::min(i + 1, edge.size() - 1)] - pad[i ? i - 1 : 0], north));
            edge[i] = pad[i] - .006 * outward - .001 * north;
            recess[i] = pad[i] - .012 * outward + .001 * north;
        }
        loft(PadStitch, pad, edge, 9, -.0009);
        loft(PadPiping, edge, recess, 9, .0006);
        loft(Headliner, pad, top, 9, .012);

        // A shared station along the loom, with separate bends in the two
        // conductors. Depth spacing keeps the wires apart at the crossings.
        struct Leads {
            double u, power, ground, depth;
        };
        static constexpr Leads loom[]{
            {618, 360, 353, .5099},       {672, 330.3, 337.5, .503},  {710, 322.8, 331.1, .512},
            {743, 317.1, 319.4, .519},   {777, 308.2, 308, .525},    {797, 299.3, 301.3, .529},
            {819, 285.4, 292, .532},     {842, 272.6, 278.5, .532},  {868, 269, 268.5, .538},
            {899, 262.6, 262.8, .540},   {934, 249.2, 249.3, .544},  {974, 237.6, 236.8, .548},
            {1005, 224.3, 230.4, .550},  {1048, 203.6, 212.7, .551}, {1086, 184.5, 192.8, .551},
            {1121, 167, 169.2, .553},    {1160, 145.6, 145.4, .553}, {1192, 126.7, 127.3, .552},
            {1228, 103, 98, .5542}};
        std::array<V3, std::size(loom)> power{}, ground{};
        for (size_t i = 0; i < std::size(loom); ++i) {
            auto [u, a, b, d] = loom[i];
            power[i] = frame(u, a, d);
            ground[i] = frame(u, b, d - .00155);
        }
        cable(power, .00063);
        cable(ground, .00058);
    }
};

#include "traveler_panel.inc"
#include "traveler_surfaces.inc"
} // namespace

Geometry interior() {
    Mesh m;
    m.bow();
    m.batch();
    m.nose();
    m.batch();
    m.compass();
    m.latch();
    m.receiver();
    m.batch();
    m.starboard();
    m.batch();
    m.wings();
    return m;
}
} // namespace fly::traveler
