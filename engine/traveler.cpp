#include "traveler.hpp"
#include <array>
#include <span>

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

constexpr V3 deck(double u, double v, double z) {
    return station(u, v, z / (1. - dashboardCorrection));
}

constexpr V3 frame(double u, double v, double z) {
    double rake = std::clamp((980. - u) / 840., 0., 1.);
    return station(u, v, z / (1. - bowCorrection - rake * rakeCorrection));
}
} // namespace survey

V3 spline(Profile line, double t) {
    auto end = int(line.size()) - 1;
    auto i = std::clamp(int(t), 0, end - 1);
    auto a = line[std::max(0, i - 1)], b = line[i], c = line[i + 1], d = line[std::min(end, i + 2)];
    double s = t - i;
    return b +
           ((c - a) + ((2. * a - 5. * b + 4. * c - d) + (3. * (b - c) - a + d) * s) * s) * (.5 * s);
}

struct Mesh {
    std::vector<Vertex> vertices;

    void quad(Vertex a, Vertex b, Vertex c, Vertex d) {
        vertices.insert(vertices.end(), {a, b, c, a, c, d});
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
        for (int j = 0; j < ny; j++) {
            auto a = at(0, j), d = at(0, j + 1);
            for (int i = 1; i <= nx; i++) {
                auto b = at(i, j), c = at(i, j + 1);
                quad(a, b, c, d);
                a = b;
                d = c;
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

    void screw(V3 centre, double turn, double radius = .0048, int metal = Fastener) {
        auto side = unit(cross(centre, zenith));
        auto up = unit(cross(side, centre));
        auto r = side * std::cos(turn) + up * std::sin(turn);
        auto u = up * std::cos(turn) - side * std::sin(turn);
        parametric(metal, 24, 7, [&](double x, double y) {
            auto ray = r * std::cos(x * 2 * pi) + u * std::sin(x * 2 * pi);
            double rim = std::max(0., 1. - std::abs(y - .82) * 9.);
            return centre + radius * (y * ray - unit(centre) * (.5625 * (1. - y * y) + rim * .115));
        });
    }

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
        static constexpr V3 eyebrow[]{
            deck(214, 1655, .372),  deck(457, 1513, .384),  deck(735, 1338, .421),
            deck(945, 1209, .448),  deck(1143, 1118, .475), deck(1315, 1064, .496),
            deck(1428, 1040, .503), deck(1576, 1029, .514), deck(1707, 1010, .518),
            deck(1844, 990, .516),  deck(1954, 976, .514),  deck(2080, 975, .511),
            deck(2224, 991, .501),  deck(2457, 1011, .487), deck(2680, 1053, .44),
            deck(2968, 1274, .361)};
        std::array<V3, std::size(seam)> gasket{}, lip{}, front{};
        for (size_t i = 0; i < gasket.size(); ++i) {
            gasket[i] = seam[i] - .004 * zenith;
            lip[i] = eyebrow[i] - .005 * zenith - .002 * north;
            front[i] = lip[i] - .23 * zenith - .028 * north;
        }
        loft(CowlGasket, seam, gasket);
        loft(Felt, gasket, eyebrow, 6, .004);
        loft(PanelLip, eyebrow, lip);
        loft(Panel, lip, front);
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
        auto centre = station(1787, 199, .667);
        auto right = unit(tr - tl) * .0331;
        auto up = unit(tl - bl) * .0351;
        parametric(CompassFace, 72, 1, [&](double x, double y) {
            return centre + y * (std::cos(x * 2 * pi) * up + std::sin(x * 2 * pi) * right) -
                   .003 * north;
        });
        static constexpr V3 cap[]{station(1591, -11, .511), station(1615, 21, .51),
                                  station(1653, 22, .514),  station(1690, 35, .514),
                                  station(1712, 32, .514),  station(1732, 45, .515),
                                  station(1894, 40, .513),  station(2006, 22, .507)};
        static constexpr V3 top[]{station(1431, -154, .49), station(1704, -149, .501),
                                  station(2097, -170, .495)};
        loft(Headliner, cap, top);
        static constexpr V3 socket[]{station(1689, -28, .63), station(1719, 40, .64),
                                     station(1714, 68, .65), station(1692, 81, .66)};
        static constexpr V3 clamp[]{station(1882, -48, .622), station(1862, 41, .63),
                                    station(1856, 66, .64), station(1839, 79, .65)};
        loft(CompassCase, socket, clamp);
        static constexpr V3 foot[]{station(1705, 315, .715), station(1735, 322, .701),
                                   station(1808, 320, .675), station(1871, 306, .664)};
        static constexpr V3 lip[]{station(1711, 350, .722), station(1734, 354, .708),
                                  station(1805, 335, .681), station(1873, 311, .662)};
        loft(CompassBase, foot, lip, 4, .008);
        screw(station(1839, 316, .646), .8, .0018, Polished);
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

    void bow() {
        // Inner edge, retaining flange and moulding around the side light.
        using survey::flange;
        using survey::seal;
        using survey::trim;
        static_assert(std::size(seal) == std::size(flange) && std::size(flange) == std::size(trim));
        loft(Gasket, seal, flange, 5, .004);
        loft(FrameLiner, flange, trim, 5, -.016);
        using survey::side;
        loft(Reveal, side, Profile(trim).first(std::size(side)), 5, .001);
        using survey::frame;
        static constexpr V3 pad[]{frame(121, -298, .38),  frame(334, 0, .397),
                                  frame(424, 99, .415),   frame(516, 133, .43),
                                  frame(646, 88, .449),   frame(850, 9, .473),
                                  frame(1100, -85, .477), frame(1670, -212, .457)};
        static constexpr V3 top[]{frame(121, -654, .289),  frame(358, -645, .328),
                                  frame(514, -628, .346),  frame(631, -600, .357),
                                  frame(761, -561, .365),  frame(934, -539, .371),
                                  frame(1210, -543, .389), frame(1740, -606, .4)};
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
        screw(frame(832, 126, .498), .25);
        screw(frame(1029, 52, .514), -.28);
        screw(frame(1229, -5, .521), .44);

        static constexpr V3 power[]{frame(618, 360, .490),  frame(690, 329, .510),
                                    frame(771, 308, .527),  frame(837, 273, .538),
                                    frame(894, 263, .54),   frame(957, 240, .548),
                                    frame(999, 228, .55),   frame(1067, 195, .55),
                                    frame(1133, 158, .552), frame(1229, 100, .556)};
        static constexpr V3 ground[]{frame(625, 353, .490),  frame(692, 336, .511),
                                     frame(788, 305, .53),   frame(848, 273, .538),
                                     frame(891, 263, .54),   frame(969, 237, .549),
                                     frame(1015, 223, .55),  frame(1074, 197, .55),
                                     frame(1111, 173, .551), frame(1220, 106, .556)};
        cable(power, .00055);
        cable(ground, .00049);
    }
};
} // namespace

std::vector<Vertex> interior() {
    Mesh m;
    m.bow();
    m.nose();
    m.compass();
    m.receiver();
    return std::move(m.vertices);
}
} // namespace fly::traveler
