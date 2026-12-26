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

    void screw(V3 centre, double turn) {
        auto side = unit(cross(centre, zenith));
        auto up = unit(cross(side, centre));
        auto r = side * std::cos(turn) + up * std::sin(turn);
        auto u = up * std::cos(turn) - side * std::sin(turn);
        parametric(Fastener, 24, 7, [&](double x, double y) {
            auto ray = r * std::cos(x * 2 * pi) + u * std::sin(x * 2 * pi);
            double rim = std::max(0., 1. - std::abs(y - .82) * 9.);
            return centre + .0048 * y * ray - unit(centre) * (.0027 * (1. - y * y) + rim * .00055);
        });
    }

    // Raised spine of the engine cover and its joint to the windscreen.
    void nose() {
        static constexpr V3 crest[]{
            station(452, 1411, 1.31), station(634, 1080, 1.53),  station(740, 978, 1.69),
            station(806, 927, 1.79),  station(901, 890, 1.87),   station(1008, 859, 1.94),
            station(1070, 850, 1.98), station(1111, 844, 2.01),  station(1168, 844, 2.01),
            station(1272, 857, 1.93), station(1402, 878, 1.77),  station(1551, 904, 1.62),
            station(1680, 936, 1.47), station(1824, 1046, 1.34), station(2070, 1431, 1.14)};
        static constexpr V3 base[]{
            station(145, 1710, .845),  station(397, 1414, .921),  station(703, 1251, .987),
            station(884, 1137, 1.05),  station(1010, 1038, 1.09), station(1169, 993, 1.11),
            station(1330, 965, 1.13),  station(1525, 936, 1.13),  station(1768, 991, 1.09),
            station(1993, 1138, 1.02), station(2210, 1390, .98),  station(2505, 1732, .826)};
        loft(Cowling, crest, base, 6, .019);

        static constexpr V3 seam[]{
            station(354, 1376, .487), station(514, 1212, .532), station(732, 1069, .58),
            station(881, 1013, .628), station(979, 987, .641),  station(1090, 959, .656),
            station(1164, 946, .664), station(1295, 926, .677), station(1403, 919, .68),
            station(1493, 918, .678), station(1606, 921, .675), station(1705, 929, .668),
            station(1857, 949, .654), station(2040, 981, .629), station(2270, 1030, .589),
            station(2618, 1254, .493)};
        static constexpr V3 eyebrow[]{
            station(214, 1655, .372),  station(457, 1513, .384),  station(735, 1338, .421),
            station(945, 1209, .448),  station(1143, 1118, .475), station(1315, 1064, .496),
            station(1428, 1040, .503), station(1576, 1029, .514), station(1707, 1010, .518),
            station(1844, 990, .516),  station(1954, 976, .514),  station(2080, 975, .511),
            station(2224, 991, .501),  station(2457, 1011, .487), station(2680, 1053, .44),
            station(2968, 1274, .361)};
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

    void bow() {
        // Inner edge, retaining flange and moulding around the side light.
        static constexpr V3 seal[]{
            station(-7, 1380, .308), station(53, 1075, .328),  station(82, 975, .335),
            station(143, 845, .350), station(236, 715, .380),  station(353, 585, .417),
            station(425, 520, .439), station(500, 458, .461),  station(600, 386, .486),
            station(674, 339, .502), station(800, 269, .523),  station(901, 226, .537),
            station(1000, 183, .55), station(1100, 148, .554), station(1200, 121, .557),
            station(1300, 97, .558), station(1450, 70, .552),  station(1600, 52, .543),
            station(1840, 32, .538), station(2170, 38, .51),   station(2550, 190, .48)};
        static constexpr V3 flange[]{
            station(-86, 1374, .285), station(-22, 1053, .306), station(10, 946, .313),
            station(76, 805, .330),   station(173, 664, .359),  station(297, 531, .395),
            station(377, 464, .416),  station(457, 402, .439),  station(561, 328, .464),
            station(640, 280, .48),   station(770, 210, .502),  station(874, 164, .516),
            station(978, 124, .528),  station(1082, 90, .532),  station(1184, 59, .535),
            station(1287, 32, .536),  station(1441, 13, .532),  station(1595, 6, .523),
            station(1838, -21, .518), station(2190, -20, .49),  station(2580, 125, .46)};
        static constexpr V3 trim[]{
            station(-501, 1060, .235), station(-352, 885, .246),  station(-185, 725, .264),
            station(-59, 595, .285),   station(31, 502, .305),    station(105, 405, .331),
            station(138, 346, .341),   station(151, 290, .344),   station(138, 256, .344),
            station(95, 218, .342),    station(5, 163, .329),     station(-130, 87, .321),
            station(-312, -33, .305),  station(-284, -408, .312), station(82, -508, .327),
            station(489, -549, .357),  station(938, -561, .389),  station(1410, -544, .414),
            station(1879, -538, .421), station(2290, -441, .423), station(2850, -289, .418)};
        static_assert(std::size(seal) == std::size(flange) && std::size(flange) == std::size(trim));
        loft(Gasket, seal, flange, 5, .004);
        loft(FrameLiner, flange, trim, 5, -.016);
        static constexpr V3 side[]{
            station(-593, 1024, .242), station(-399, 840, .251), station(-221, 671, .272),
            station(-111, 565, .284),  station(-8, 476, .297),   station(66, 378, .315),
            station(94, 321, .326),    station(108, 281, .330),  station(100, 246, .331),
            station(68, 218, .326),    station(-11, 176, .319),  station(-140, 107, .312),
            station(-330, -18, .293)};
        loft(Reveal, side, Profile(trim).first(std::size(side)), 5, .001);
        static constexpr V3 pad[]{station(121, -298, .38),  station(334, 0, .397),
                                  station(424, 99, .415),   station(516, 133, .43),
                                  station(646, 88, .449),   station(850, 9, .473),
                                  station(1100, -85, .477), station(1670, -212, .457)};
        static constexpr V3 top[]{station(121, -654, .289),  station(358, -645, .328),
                                  station(514, -628, .346),  station(631, -600, .357),
                                  station(761, -561, .365),  station(934, -539, .371),
                                  station(1210, -543, .389), station(1740, -606, .4)};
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
        screw(station(832, 126, .498), .25);
        screw(station(1029, 52, .514), -.28);
        screw(station(1229, -5, .521), .44);

        static constexpr V3 power[]{station(618, 360, .490),  station(690, 329, .510),
                                    station(771, 308, .527),  station(837, 273, .538),
                                    station(894, 263, .54),   station(957, 240, .548),
                                    station(999, 228, .55),   station(1067, 195, .55),
                                    station(1133, 158, .552), station(1229, 100, .556)};
        static constexpr V3 ground[]{station(625, 353, .490),  station(692, 336, .511),
                                     station(788, 305, .53),   station(848, 273, .538),
                                     station(891, 263, .54),   station(969, 237, .549),
                                     station(1015, 223, .55),  station(1074, 197, .55),
                                     station(1111, 173, .551), station(1220, 106, .556)};
        cable(power, .00055);
        cable(ground, .00049);
    }
};
} // namespace

std::vector<Vertex> interior() {
    Mesh m;
    m.bow();
    m.nose();
    return std::move(m.vertices);
}
} // namespace fly::traveler
