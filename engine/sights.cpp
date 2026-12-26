#include "cockpit.hpp"

namespace fly::wyvern {
namespace {
// Static low carriage. Coordinates in body metres. The clear plate and
// polished edge share stations so there is no seam through the aperture.
constexpr V3 lower{0, .602, 1.410}, upper{0, .554, 1.458};
#include "sights_layout.inc"

// Extrude a stepped profile in the transverse direction. Each station
// spans a full vertical interval, including the cut-outs under the arches.
struct Section {
    double y, low, high;
};

template <size_t N>
void pressing(Builder &b, Finish m, double x, double width, const Section (&profile)[N]) {
    auto p = [&](size_t i, int z, double u) {
        auto [y, low, high] = profile[i];
        return V3{x + width * (u - .5), y, z ? high : low};
    };
    for (int end : {0, 1}) {
        uint32_t first = b.vertices.size();
        for (size_t i = 0; i < N; ++i) {
            for (int z : {0, 1}) {
                b.vertices.push_back({pack(p(i, z, end), m),
                                      pack(end ? east : -east, b.occlusion),
                                      {float(z), float(i) / (N - 1), b.part, b.detail}});
            }
        }
        b.grid(first, 1, N - 1, end != 0);
        const size_t k = end ? N - 1 : 0;
        b.patch(
            m, 1, 1, [&](double u, double v) { return p(k, 0, u) * (1 - v) + p(k, 1, u) * v; },
            end != 0);
    }
    for (int z : {0, 1}) {
        for (size_t i = 1; i < N; ++i) {
            b.patch(
                m, 1, 1,
                [&](double u, double v) { return p(i - 1, z, u) * (1 - v) + p(i, z, u) * v; },
                z == 0);
        }
    }
}

// One station along a moulded shoulder has three vertices. The
// perimeter closes on the first station without repeating it.
void shoulder(Builder &b, uint32_t base, int i, int count) {
    uint32_t u = base + 1 + 3 * i, v = base + 1 + 3 * ((i + 1) % count);
    b.indices.insert(b.indices.end(), {u, v, v + 1, u, v + 1, u + 1, u + 1, v + 1, v + 2, u + 1,
                                       v + 2, u + 2, base, u + 2, v + 2});
}

// Turned metal or Bakelite with a single bevel. Keep the two parent
// normals along its edges so the large flat face never appears swollen.
// No hidden base, UV seam or repeated face vertices.
void boss(Builder &b, Finish m, V3 p, V3 axis, double radius, double height, int sides) {
    V3 r = unit(cross(axis, std::abs(axis.z) < .99 ? zenith : north));
    V3 t = cross(axis, r);
    double bevel = std::min(radius * .12, height * .45);
    uint32_t base = b.vertices.size();
    auto vertex = [&](V3 point, V3 normal) {
        b.vertices.push_back({pack(point, m), pack(normal, b.occlusion), {0, 0, b.part, b.detail}});
    };
    V3 top = p + axis * height;
    vertex(top, axis);
    for (int i = 0; i < sides; ++i) {
        double a = i * (2 * pi / sides);
        V3 n = r * std::cos(a) + t * std::sin(a);
        vertex(p + n * radius, n);
        vertex(top + n * radius - axis * bevel, n);
        vertex(top + n * (radius - bevel), axis);
        shoulder(b, base, i, sides);
    }
}

void lenses(Builder &b) {
    for (double x : {-sightLensX, sightLensX}) {
        V3 centre{x, sightLensY, sightLensZ};
        constexpr int sides = 20;
        // A rolled lip and a dark inner rim seat the crown. The last
        // station and the edge of the glass share their positions.
        uint32_t base = b.vertices.size();
        for (int i = 0; i < sides; ++i) {
            double a = i * (2 * pi / sides);
            V3 n{std::cos(a), std::sin(a), 0};
            auto vertex = [&](double r, double z, V3 normal) {
                b.vertices.push_back({pack(centre + n * r + zenith * z, instrument),
                                      pack(normal, b.occlusion),
                                      {0, 0, b.part, 0}});
            };
            vertex(.028, -.0031, n);
            vertex(.028, .0002, n);
            vertex(.0272, .0010, zenith);
            vertex(.0258, .0010, zenith);
            vertex(sightLensRadius, 0, -n);
            uint32_t u = base + 5 * i, v = base + 5 * ((i + 1) % sides);
            for (int j = 0; j < 4; ++j, ++u, ++v) {
                b.indices.insert(b.indices.end(), {u, v, v + 1, u, v + 1, u + 1});
            }
        }
        // Shallow crowns. The interpolated normal changes the reflection
        // continuously over each lens, even at grazing incidence.
        uint32_t first = b.vertices.size();
        b.vertices.push_back({pack(centre + zenith * .0019, reflector),
                              pack(zenith, b.occlusion),
                              {.5f, .5f, b.part, 0}});
        for (int i = 0; i < sides; ++i) {
            double a = i * (2 * pi / sides);
            V3 n{std::cos(a), std::sin(a), 0};
            b.vertices.push_back({pack(centre + n * sightLensRadius, reflector),
                                  pack(unit(zenith + n * sightLensSlope), b.occlusion),
                                  {float(.5 + .5 * n.x), float(.5 + .5 * n.y), b.part, 0}});
            b.indices.insert(b.indices.end(), {first, first + 1 + i, first + 1 + (i + 1) % sides});
        }
    }
    for (double x : {-.062, .062}) {
        cockpitBolt(b, {x, sightLensY, 1.399}, zenith, .0027);
    }
}

void supports(Builder &b) {
    // Stampings carry the pane at both ends. The hinge and flat tinted
    // shade are forward of the lenses and lie against the top of the case.
    constexpr Section bracket[]{{.545, 1.392, 1.457}, {.550, 1.387, 1.462}, {.558, 1.392, 1.462},
                                {.568, 1.426, 1.462}, {.574, 1.434, 1.462}, {.581, 1.436, 1.462},
                                {.588, 1.434, 1.462}, {.594, 1.426, 1.462}, {.606, 1.392, 1.462},
                                {.616, 1.387, 1.462}, {.621, 1.392, 1.457}};
    for (double side : {-1., 1.}) {
        pressing(b, instrument, side * .0695, .003, bracket);
        for (double y : {.552, .614}) {
            for (double z : {1.395, 1.455}) {
                cockpitBolt(b, {side * .071, y, z}, east * side, .0039);
            }
        }
    }
    // Ground edge, visible as a narrow strip at the top of the glass.
    const V3 outward = unit(upper - lower);
    const V3 across = cross(outward, east);
    b.patch(reflector, 1, 1, [&](double u, double v) {
        return upper + east * (sightHalfWidth * (2 * u - 1)) + across * ((v - .5) * .0035);
    });
    b.box(reflector, {0, .629, 1.403}, {.061, .024, .001});
    b.box(instrument, {0, .629, 1.401}, {.065, .027, .0021});
    b.rod(instrument, {-.070, .653, 1.405}, {.070, .653, 1.405}, .0036, -1, 8);
    for (double s : {-1., 1.}) {
        b.box(panel, {s * .063, .650, 1.394}, {.004, .008, .012});
        cockpitBolt(b, {s * .070, .653, 1.405}, east * s, .0036);
    }
    // Port sun visor link and grip.
    constexpr V3 pivot{-.073, .631, 1.342}, handle{-.073, .564, 1.391};
    constexpr V3 path[]{
        handle, {-.073, .615, 1.371}, pivot, {-.073, .648, 1.385}, {-.073, .653, 1.405}};
    for (size_t i = 1; i < std::size(path); ++i) {
        V3 a = path[i - 1], c = path[i];
        V3 tangent = unit(c - a);
        b.box(instrument, (a + c) * .5, {.002, .5 * fly::length(c - a) + .001, .0043},
              {east, tangent, cross(east, tangent)});
    }
    for (V3 p : {pivot, path[3]}) {
        boss(b, instrument, p + east * .005, -east, .006, .0075, 10);
        cockpitBolt(b, p - east * .0025, -east, .0042);
    }
    boss(b, rocker, handle - east * .001, -east, .0044, .012, 10);
}

// Shallow cast cover under the scale, with a rounded shoulder joining
// the return to the flat stamping. All sizes lie in the slanted face.
void cover(Builder &b, V3 hub, V3 out, V3 up) {
    V3 c = hub - up * .041;
    constexpr int steps = 4;
    uint32_t base = b.vertices.size();
    auto vertex = [&](V3 p, V3 n) {
        b.vertices.push_back({pack(p, instrument), pack(n, b.occlusion), {0, 0, b.part, 0}});
    };
    vertex(c + out * .0045, out);
    for (int i = 0; i < 4 * steps; ++i) {
        double quadrant = pi * .5 * (i / steps);
        double a = quadrant + pi * .5 * (i % steps) / (steps - 1);
        V3 n = east * std::cos(a) + up * std::sin(a);
        V3 k = c + east * (i / steps == 0 || i / steps == 3 ? .040 : -.040) +
               up * (i < 2 * steps ? .015 : -.015);
        vertex(k + n * .0175 - out * .0005, n);
        vertex(k + n * .0175 + out * .002, n);
        vertex(k + n * .015 + out * .0045, out);
        shoulder(b, base, i, 4 * steps);
    }
    for (double s : {-1., 1.}) {
        cockpitBolt(b, c + east * (.046 * s) - up * .018 + out * .0045, out, .0031);
    }
}

void faceplate(Builder &b) {
    // The upper face leans back with the rear surface of the casting.
    V3 out = unit(V3{0, -.106, -.027}), up = cross(out, east);
    V3 hub{0, .556, 1.336};
    auto radial = [&](double u) { return -east * std::cos(pi * u) - up * std::sin(pi * u); };
    constexpr double inner = .033, outer = .054, depth = .007;
    // Start with the foreground pieces so early depth testing can
    // reject the covered portions of the knob, scale and casting.
    // Static Bakelite wing knob and white index stripe.
    V3 bar = unit(east + up * .13), across = cross(out, bar);
    auto wingPoint = [&](double u, double v, double h) {
        double t = 2 * u - 1, s = 2 * v - 1, arch = 1 - t * t;
        double width = .0018 + .0045 * arch;
        double height = .015 + .004 * arch * (1 - .5 * s * s);
        return hub + bar * (.033 * t) + across * (s * width) + out * std::lerp(.011, height, h);
    };
    b.detail = 4;
    b.patch(rocker, 4, 1, [&](double u, double v) {
        return wingPoint(.5 * u, .5, 1) + across * ((v - .5) * .0017) + out * .00015;
    });
    b.detail = 0;
    boss(b, rocker, hub + out * .018, out, .006, .003, 12);
    b.patch(rocker, 8, 2, [&](double u, double v) { return wingPoint(u, v, 1); });
    b.patch(rocker, 8, 1, [&](double u, double v) { return wingPoint(u, v, 0); }, true);
    for (double end : {0., 1.}) {
        b.patch(rocker, 8, 1, [&](double u, double v) { return wingPoint(u, end, v); }, end > 0);
        b.patch(rocker, 1, 1, [&](double u, double v) { return wingPoint(end, u, v); }, end == 0);
    }
    boss(b, rocker, hub + out * .004, out, .019, .008, 16);
    boss(b, instrument, hub, out, .031, .005, 20);

    // Small service window beside the scale.
    V3 window = hub - east * .048 + up * .011;
    b.detail = 13;
    boss(b, rocker, window + out * .004, out, .0068, .0017, 12);
    b.detail = 0;
    boss(b, instrument, window, out, .009, .004, 12);

    // The photographed engraving has more closely spaced figures on
    // the right. Reduce the type size there so its glyphs cannot overlap.
    struct Tick {
        double angle;
        std::string_view text;
    };

    constexpr Tick marks[]{{7, "30"},    {43, "40"},   {66, "50"},   {83, "60"},
                           {98, "70"},   {111, "80"},  {122, "90"},  {132, "100"},
                           {142, "110"}, {152, "120"}, {163, "140"}, {174, "160"}};
    for (auto [angle, text] : marks) {
        V3 d = radial(angle / 180.), tangent = cross(out, d);
        V3 origin = hub + out * depth;
        b.detail = 4;
        b.patch(instrument, 1, 1, [&](double x, double y) {
            return origin + d * (.039 - y * .0055) + tangent * ((x - .5) * .0012) + out * .00012;
        });
        b.detail = 0;
        cockpitLabel(b, origin + d * .0435, tangent, -d, text.size() == 3 ? .0029 : .004, text);
    }
    for (double u : {.22, .78}) {
        cockpitBolt(b, hub + radial(u) * .051 + out * depth, out, .0027);
    }

    // Inverted black half-dial with an engraved scale.
    b.patch(instrument, 1, 24, [&](double u, double v) {
        return hub + out * depth + radial(v) * std::lerp(inner, outer, u);
    });
    for (double radius : {inner, outer}) {
        b.patch(
            instrument, 24, 1,
            [&](double u, double v) { return hub + radial(u) * radius + out * (v * depth); },
            radius == inner);
    }
    for (double end : {0., 1.}) {
        b.patch(
            instrument, 1, 1,
            [&](double u, double v) {
                return hub + radial(end) * std::lerp(inner, outer, u) + out * (v * depth);
            },
            end == 1.);
    }

    cover(b, hub, out, up);
}

void carriage(Builder &b) {
    b.detail = 2;
    boss(b, rocker, {0, .569, 1.234}, -north, .010, .013, 12);
    b.detail = 0;
    boss(b, instrument, {0, .573, 1.234}, -north, .013, .004, 12);
    b.box(panel, {0, .616, 1.256}, {.076, .054, .006});
    b.box(panel, {0, .598, 1.236}, {.037, .025, .0142});
    for (double s : {-1., 1.}) {
        cockpitBolt(b, {s * .071, .581, 1.233}, -north);
        b.box(instrument, {s * .071, .610, 1.251}, {.0045, .029, .028});
    }
}

void housing(Builder &b) {
    constexpr Section casing[]{{sightRear, 1.391, 1.399},
                               {.574, 1.265, 1.399},
                               {.580, 1.261, 1.399},
                               {.647, 1.261, 1.399},
                               {sightFront, 1.267, 1.378}};
    pressing(b, texturePlate, 0, 2 * sightHalfWidth, casing);
    for (double x : {-sightLensX, sightLensX}) {
        boss(b, instrument, {x, sightFront, 1.353}, north, .024, .039, 12);
    }
    // Port drum with a fine knurled grip. The knurl is filtered by the
    // shared material and needs no microscopic geometry.
    V3 pivot{-.068, .604, 1.296};
    constexpr std::string_view drum[]{"4", "5", "6", "7", "8"};
    for (size_t i = 0; i < std::size(drum); ++i) {
        double a = rad(22.5 * (1.5 - i));
        V3 n{0, -std::cos(a), std::sin(a)};
        V3 p = pivot - east * .009 + n * (.031 * std::cos(pi / 16));
        cockpitLabel(b, p, east, cross(n, east), .0045, drum[i]);
        b.detail = 4;
        b.patch(panel, 1, 1, [&](double u, double v) {
            return p + east * (.0025 + .0035 * u) + cross(n, east) * (.0008 * (v - .5)) +
                   n * .00012;
        });
        b.detail = 0;
    }
    V3 grip{-.097, .587, 1.278};
    boss(b, rocker, grip + east * .021, -east, .0058, .021, 12);
    b.rod(rocker, grip + east * .001, grip, .005, .0085, 12);
    b.detail = 15;
    b.rod(rocker, grip, grip - east * .007, .0085, -1, 12);
    b.detail = 0;
    boss(b, instrument, grip - east * .007, -east, .0085, .001, 12);
    cockpitBolt(b, pivot - east * .022, -east, .004);
    boss(b, instrument, pivot - east * .020, -east, .028, .002, 16);
    b.detail = 15;
    b.rod(rocker, pivot - east * .013, pivot - east * .020, .028, -1, 16);
    b.detail = 0;
    boss(b, panel, pivot, -east, .031, .014, 16);

    // Riveted maker's plate on the opposite cheek.
    b.box(panel, {.069, .611, 1.304}, {.001, .025, .014});
    for (double y : {.589, .633}) {
        for (double z : {1.293, 1.315}) {
            cockpitBolt(b, {.070, y, z}, east, .0022);
        }
    }
    cockpitLabel(b, {.070, .611, 1.311}, north, zenith, .004, "GGS MK 4E");
    cockpitLabel(b, {.070, .611, 1.304}, north, zenith, .004, "REF 8B/2908");
    cockpitLabel(b, {.070, .611, 1.297}, north, zenith, .004, "24 VOLTS");
}

void buffer(Builder &b) {
    // Protective pad with a soft roll and chamfered ends. The perimeter
    // is shared along its entire length, including the end caps.
    constexpr V3 pad[]{{0, .509, 1.370}, {0, .512, 1.360}, {0, .517, 1.354}, {0, .524, 1.351},
                       {0, .540, 1.351}, {0, .551, 1.357}, {0, .551, 1.390}, {0, .546, 1.399},
                       {0, .538, 1.404}, {0, .524, 1.404}, {0, .517, 1.402}, {0, .512, 1.397},
                       {0, .509, 1.388}};
    constexpr V3 c{0, .530, 1.378};
    constexpr uint32_t count = std::size(pad);
    uint32_t first = b.vertices.size();
    auto vertex = [&](V3 p, V3 normal) {
        b.vertices.push_back({pack(p, leather), pack(normal, b.occlusion), {0, 0, b.part, 1}});
    };
    vertex(c - east * sightHalfWidth, -east);
    vertex(c + east * sightHalfWidth, east);
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t j = (i + 1) % count;
        V3 n = unit(cross(pad[j] - pad[(i + count - 1) % count], east));
        V3 rim = c + (pad[i] - c) * .79;
        vertex(rim - east * sightHalfWidth, -east);
        vertex(pad[i] - east * .063, n);
        vertex(pad[i] + east * .063, n);
        vertex(rim + east * sightHalfWidth, east);
        uint32_t a = first + 2 + i * 4, d = first + 2 + j * 4;
        b.indices.insert(b.indices.end(), {first, d, a, first + 1, a + 3, d + 3});
        for (int k = 0; k < 3; ++k, ++a, ++d) {
            b.indices.insert(b.indices.end(), {a, d, d + 1, a, d + 1, a + 1});
        }
    }
    b.rod(instrument, {-.068, .542, 1.400}, {.068, .542, 1.400}, .0027, -1, 8);
}
} // namespace

void sights(Builder &b) {
    auto detail = b.detail;
    b.detail = 0;
    // Coarse front-to-back order from the crew station. Keep each
    // fitting contiguous and present all geometry in one opaque draw.
    buffer(b);
    faceplate(b);
    lenses(b);
    supports(b);
    housing(b);
    carriage(b);
    b.detail = detail;
}

void sightsGlass(Builder &b) {
    auto detail = b.detail;
    b.detail = 1;
    b.patch(
        glass, 1, 1,
        [](double u, double v) {
            return lower + (upper - lower) * v + east * (sightHalfWidth * (2 * u - 1));
        },
        true);
    b.detail = detail;
}
} // namespace fly::wyvern
