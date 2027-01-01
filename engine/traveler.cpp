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
        vertices.reserve(51200);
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

    // UV and VU give the cross product order for the outside of one patch.
    // Different pieces with the same finish can have opposite parameterizations.
    enum class Facing { TowardEye, UV, VU };
    template <Facing side = Facing::TowardEye, typename Surface>
    void parametric(int part, int nx, int ny, Surface surface) {
        auto at = [&](int i, int j) {
            double x = double(i) / nx, y = double(j) / ny;
            V3 p = surface(x, y);
            V3 dx = surface(std::min(1., x + .0001), y) - surface(std::max(0., x - .0001), y);
            V3 dy = surface(x, std::min(1., y + .0001)) - surface(x, std::max(0., y - .0001));
            V3 n = unit(cross(dx, dy));
            if (side == Facing::VU || (side == Facing::TowardEye && dot(n, p) > 0.)) {
                n = -n;
            }
            return Vertex{pack(p, part), pack(n), pack({x, y, 0.})};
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
                if constexpr (side == Facing::VU) {
                    face(a, a + step, a + step + 1, a + 1);
                } else {
                    face(a, a + 1, a + step + 1, a + step);
                }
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

    void cable(Profile curve, double radius, int part = Harness) {
        parametric(
            part, (int(curve.size()) - 1) * 5, part == Harness ? 6 : 12, [&](double u, double v) {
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
    void fitting(Vertex seat, double turn, bool screw) {
        const auto axis = unit(seat.normal.xyz());
        const auto side = unit(cross(zenith, axis), east);
        const auto up = cross(axis, side);
        const auto centre = seat.point.xyz();
        auto radial = [&](int i, int sides) {
            double a = turn + 2. * pi * (i % sides) / sides;
            return side * std::cos(a) + up * std::sin(a);
        };

        if (screw) {
            // A broad truss head sits flush on the port land. Continue
            // the dome into a four-wing drive with a tapered socket.
            constexpr int sides = 24;
            auto first = startOfBlock(7 * sides + 1);
            for (int i = 0; i < sides; ++i) {
                auto dir = radial(i, sides);
                auto add = [&](double r, double h, double slope, float polish) {
                    auto p = centre + .001 * (r * dir + h * axis);
                    auto n = unit(axis + slope * dir);
                    vertices.push_back({pack(p, Fastener), pack(n), {polish, .94f, -1.f}});
                };
                constexpr double drive[]{2.12, 1.94, 1., .71, 1., 1.94};
                double r = drive[i % 6];
                add(4.76, 0., 8., .26f);
                add(4.76, .35, 2.8, .38f);
                add(4.18, 1.15, .95, .44f);
                add(3.43, 1.72, .57, .44f);
                add(2.40, 2.13, .32, .44f);
                add(r, 2.50 - .065 * r * r, .13 * r, .44f);
                add(.57 * r, .86, -2., .015f);
            }
            auto bottom = uint16_t(vertices.size());
            vertices.push_back(
                {pack(centre + .00046 * axis, Fastener), pack(axis), {.01f, .34f, -1.f}});
            for (int i = 0; i < sides; ++i) {
                size_t a = first + i * 7, b = first + (i + 1) % sides * 7;
                for (int j = 0; j < 6; ++j) {
                    face(a + j, b + j, b + j + 1, a + j + 1);
                }
                indices.insert(indices.end(), {uint16_t(a + 6), uint16_t(b + 6), bottom});
            }
            return;
        }

        struct Section {
            double r, h;
        };

        auto strip = [&](int sides, Section low, Section high, double reflectance, double gloss) {
            double dr = low.r - high.r, dh = high.h - low.h;
            double rise = sides == 6 ? dr * std::cos(pi / 6) : dr;
            auto at = [&](Section p, V3 dir, V3 meridian) {
                auto n = unit(meridian * dh + axis * rise);
                auto point = centre + .001 * (p.r * dir + p.h * axis);
                return Vertex{
                    pack(point, Fastener), pack(n), {float(reflectance), float(gloss), -1.f}};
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
        // Join one wrench flat to three segments of the turned shoulder.
        // The circular edge is outside on the washer, inside on the collar.
        auto shoulder = [&](Section hex, double radius, float reflectance, float gloss) {
            auto at = [&](double r, V3 dir) {
                auto p = centre + .001 * (r * dir + hex.h * axis);
                return Vertex{pack(p, Fastener), pack(axis), {reflectance, gloss, -1.f}};
            };
            for (int i = 0; i < 6; ++i) {
                auto a = at(hex.r, radial(i, 6)), b = at(hex.r, radial(i + 1, 6));
                auto circle = [&](int j) { return at(radius, radial(3 * i + j, 18)); };
                if (radius > hex.r) {
                    quad(a, circle(0), circle(1), b);
                    quad(b, circle(1), circle(2), circle(3));
                } else {
                    quad(a, b, circle(1), circle(0));
                    quad(b, circle(3), circle(2), circle(1));
                }
            }
        };
        // Low-profile locknut on a 3/8 inch OD washer. Millimetres.
        constexpr Section heel{4.44, .81}, bevel{5.02, 1.23};
        constexpr Section flat{5.02, 2.68}, neck{4.14, 3.25};
        constexpr Section rolled{3.23, 3.25}, rim{3.23, 4.71}, crown{2.95, 5.39};
        strip(18, {4.76, 0}, {4.76, .54}, .33, .84);
        strip(18, {4.76, .54}, {4.54, .81}, .58, .81);
        shoulder(heel, 4.54, .36f, .74f);
        strip(6, heel, bevel, .27, .68);
        strip(6, bevel, flat, .53, .81);
        strip(6, flat, neck, .54, .82);
        shoulder(neck, rolled.r, .28f, .65f);
        strip(18, rolled, rim, .19, .53);
        strip(18, rim, crown, .22, .62);
        strip(18, crown, {2.08, 5.39}, .19, .55);
        strip(18, {2.08, 5.39}, {2.08, 6.05}, .34, .43);
        strip(18, {2.08, 6.05}, {1.82, 6.35}, .59, .70);
        strip(18, {1.82, 6.35}, {0, 6.35}, .56, .46);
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
    // The stamped plates carry reflectance instead of the local depth.
    void stock(int part, const Fillet &piece, float reflectance = 0.f) {
        auto vert = [&](Fillet::Sample s) {
            auto uv = pack(1000. * s.local);
            if (reflectance > 0.f) {
                uv.z = reflectance;
            }
            return Vertex{pack(s.position, part), pack(s.normal), uv};
        };
        piece.surface(
            [&](auto a, auto b, auto c, auto d) { quad(vert(a), vert(b), vert(c), vert(d)); });
    }

    // The moulding necks down to leave a slot for the thumb release.
    // Sweep the rolled edge around the outline, including the inside
    // corner of that slot. Work in millimetres in the face of the part.
    void latchCover(V3 base, Axes lid) {
        // The last coordinate is the rise into the roof trim, which
        // sits higher to starboard and falls away aft of the header.
        constexpr V3 outline[]{{-64, -93, 49}, {57, -93, 53}, {57, -16, 60},
                               {31, 5, 58},    {31, 42, 59},  {-64, 78, 47}};
        struct Roll {
            double inset, height, side, up;
        };
        // Heights on the upper turn are offsets from the roof seat.
        constexpr Roll profile[]{{5.6, 0., 0., -1.},     {1.64, 1.64, .707, -.707},
                                 {0., 5.6, 1., 0.},      {0., -2., 1., 0.},
                                 {.59, -.59, .71, .71}, {2., 0., 0., 1.}};
        constexpr size_t corners = std::size(outline), steps = 5, count = corners * steps;
        constexpr size_t levels = std::size(profile);
        auto first = startOfBlock(count * levels + 2);
        auto emit = [&](V3 p, V3 n) {
            vertices.push_back(
                {pack(base + lid.world(p * .001), TopCover), pack(lid.world(n)), pack(p)});
        };
        for (size_t i = 0; i < corners; ++i) {
            auto p = outline[i];
            V3 a = unit(cross(p - outline[(i + corners - 1) % corners], zenith));
            V3 b = unit(cross(outline[(i + 1) % corners] - p, zenith));
            double radius = cross(a, b).z < 0. ? -8. : 9.;
            V3 pivot = p - (a + b) * (radius / (1. + dot(a, b)));
            pivot.z = 0.;
            for (size_t j = 0; j < steps; ++j) {
                V3 n = unit(a + (b - a) * (double(j) / (steps - 1)));
                for (size_t k = 0; k < levels; ++k) {
                    Roll r = profile[k];
                    double rise = r.height + (k < levels / 2 ? 0. : p.z);
                    emit(pivot + n * (radius - r.inset) + zenith * rise,
                         unit(n * r.side + zenith * r.up));
                }
            }
        }
        auto centre = first + count * levels;
        emit({-8., -15., 0.}, -zenith);
        emit({-8., -15., 54.}, zenith);
        for (size_t i = 0; i < count; ++i) {
            auto a = first + i * levels, b = first + ((i + 1) % count) * levels;
            for (size_t j = 1; j < levels; ++j) {
                face(a + j - 1, b + j - 1, b + j, a + j);
            }
            indices.insert(indices.end(), {uint16_t(centre), uint16_t(b), uint16_t(a),
                                           uint16_t(centre + 1), uint16_t(a + levels - 1),
                                           uint16_t(b + levels - 1)});
        }
    }

    void latch() {
        auto basis = [](V3 along, V3 normal) {
            V3 z = unit(normal), y = unit(cross(z, along));
            return Axes{cross(y, z), y, z};
        };
        const Axes lid = basis({1., .061, .082}, {-.096, .297, .953});
        const V3 base{.185, .465, .216};
        // Broad housing. Its screw, release decal and over-centre catch
        // all follow the actual underside of the cover.
        latchCover(base, lid);
        V3 head = base + lid.world({-.035, .001, 0.});
        auto screw = vertices.size();
        button(head, .0033, -lid.up);
        for (size_t i = screw; i < vertices.size(); ++i) {
            auto &v = vertices[i];
            v.point.w = Fastener;
            v.coordinates = {.32f, .88f};
        }

        // The fixed strike follows the canopy bow. A second, skewed
        // channel projects back towards the lever. Keep its two bright
        // folds separate from the recessed guide between them.
        const Axes strike = basis({1., .125, .19}, {-.22, .24, .96});
        const Axes guide = basis({.94, -.29, .19}, {-.1184, .2464, .9619});
        stock(Backing, {{.181, .542, .206}, strike, {.061, .005, .020}, .0013}, .102f);
        stock(Backing, {{.176, .525, .214}, strike, {.053, .014, .009}, .0024}, .060f);
        stock(Backing, {{.1944, .525, .194}, guide, {.034, .006, .0076}, .0043}, .037f);
        stock(Catch, {{.1954, .527, .1841}, guide, {.035, .0032, .0031}, .0016}, .111f);
        stock(Catch, {{.1884, .519, .1986}, guide, {.012, .003, .001}, .0007}, .082f);
        // Turned lip of the lower channel and the steel link to the grip.
        stock(Catch, {{.1944, .5235, .1861}, guide, {.033, .0009, .0007}, .0005}, .128f);
        stock(Backing, {{.228, .514, .210}, guide, {.009, .007, .008}, .0024}, .042f);
        stock(Backing, {{.233, .519, .202}, guide, {.0105, .004, .0021}, .0014}, .026f);
        const Axes lever = basis({.095, -.983, .12}, {.093, .130, .987});
        stock(Indicator, {{.229, .494, .219}, lever, {.014, .0072, .007}, .0026});
        stock(Lever, {{.243, .501, .207}, lever, {.0215, .0047, .012}, .002});
        stock(Lever, {{.235, .506, .207}, lever, {.013, .006, .005}, .0018});
    }

    void panel(Profile lip);
    void wings();
    void starboard();
    void roof(Profile trim);

    // A flat polished head over a turned, darker shank. The third
    // material coordinate gives the face roughness on polished stock.
    void pin(V3 seat, V3 outward, double radius, float reflectance, float roughness) {
        V3 axis = unit(outward);
        V3 side = unit(cross(zenith, axis), east), up = cross(axis, side);
        V3 centre = seat + .5 * radius * axis;
        auto ray = [&](int i) {
            double a = 2. * pi * (i % 16) / 16.;
            return std::cos(a) * side + std::sin(a) * up;
        };
        auto top = [&](V3 d) {
            return Vertex{pack(centre + radius * d, Fastener), pack(axis),
                          {reflectance, 1.f, roughness}};
        };
        auto rim = [&](V3 d, double h) {
            return Vertex{pack(centre + radius * (d + h * axis), Fastener), pack(d),
                          {.06f, .32f}};
        };
        for (int i = 0; i < 16; ++i) {
            V3 a = ray(i), b = ray(i + 1);
            if (i % 2 == 0) {
                quad(top({}), top(a), top(b), top(ray(i + 2)));
            }
            quad(rim(a, -1.5), rim(b, -1.5), rim(b, 0.), rim(a, 0.));
        }
    }

    // A small tapered slide and bright rivet emerge through the mat.
    void slide() {
        // Cabin x, width and rise over the deck in mm.
        constexpr V3 tongue[]{
            {-57, .2, .2}, {-54, 9, 3.6}, {-46, 15, 6.5}, {-40, 15, 7.2},
            {-26, 10, 5.6}, {-10, 7, 3.7}, {6, 4, 2.5}, {24, .3, .3}};
        auto cover = [&](double u, double v) {
            V3 m = .001 * spline(tongue, u * (std::size(tongue) - 1));
            // The broad end follows the pressed cut. The narrow end
            // rises onto the crown, with both edges seated in the pile.
            double x = m.x + .046;
            V3 foot{m.x - .00215, 1.090 + .39 * m.x, -.3288 + x * (.071 + .14 * x)};
            double angle = (v - .5) * 1.2 * pi;
            return foot + (.5 * m.y * std::sin(angle)) * north + m.z * std::cos(angle) * zenith;
        };
        parametric(DeckSlide, 21, 8, cover);
        // Pin seated on the front slope of the first broad section.
        pin(cover(2. / 7., .20), {-.59, -.331, 1.}, .002, .36f, .070f);
    }

    // Raised spine of the engine cover and its joint to the windscreen.
    void nose() {
        auto body = datum();
        // Crown heights above the shaft at 250 and 1100 mm aft of the
        // disc, then the rise between supports. All dimensions in mm.
        // Stations every 75 mm from port to starboard, fitted to the
        // silhouette and the motion of the blade shadows.
        constexpr V3 sections[]{
            {63.7, 242.2},  {103.3, 259.3}, {137.7, 274.2}, {166.9, 287.0},
            {189.5, 297.8}, {208.0, 306.6}, {222.6, 313.0}, {232.2, 317.3},
            {234.7, 319.7}, {234.3, 320.0}, {222.3, 318.0, .6},  {205.0, 314.3, 3.6},
            {184.6, 308.5, 5.2}, {165.5, 299.7, 2.9}, {140.8, 289.3, .3},
            {107.3, 276.9}, {68.0, 262.4}};
        // The sections run right then aft. Keep the outside normal past
        // the eye's tangent on both shoulders and the deck behind them.
        parametric<Facing::VU>(Cowling, 84, 22, [&](double u, double v) {
            double d = .12 + v * (.54 + .58 * v);
            double x = (2. * u - 1.) * (.46 + .085 * d);
            V3 h = spline(sections, x / .075 + 8.);
            double crown = .001 * (h.x + (h.y - h.x) * ((d - .25) / .85));
            // The starboard upper door bows out with a tangent join
            // at both ends. The narrow rib stays on the straight crown.
            double t = (d - .607) / .347;
            double bend = std::max(0., 1. - t * t);
            crown += .001 * h.z * bend * bend;
            // Tangent joins to the rolled nose bowl and shoulders.
            double nose = std::max(0., .338 + .337 * x * x - d);
            double side = std::max(0., std::abs(x) - .323 - .090 * d);
            double z = crown - .425 * nose * nose - 3.59 * side * side;
            // The leading ends of the two doors rise either side of the
            // recessed centre hinge before flattening into the crown.
            double rib = (std::abs(x) - .039) / .025;
            double end = (d - .217) / .12;
            double lip = std::max(0., 1. - rib * rib - end * end);
            z += .0016 * lip * lip;
            return shaft::hub + body.world({x, -d, z});
        });

        using survey::deck;
        using survey::seam;
        // The survey resolves the crest in front of the radios. The
        // unseen left shoulder also has to clear the top row of bezels.
        V3 eyebrow[]{
            body.world({-.273, .705, -.426}), body.world({-.208, .740, -.342}),
            body.world({-.125, .757, -.312}), body.world({-.018, .771, -.296}),
            body.world({ .104, .787, -.292}), deck(1315, 1064, .496),
            deck(1428, 1040, .503), deck(1576, 1029, .514), deck(1707, 1010, .518),
            deck(1844, 990, .516),  deck(1954, 976, .514),  deck(2080, 975, .511),
            deck(2224, 991, .501),  deck(2457, 1011, .487), deck(2680, 1053, .44),
            deck(2968, 1274, .361)};
        // Tangent stations of the curved eyebrow in the cabin survey.
        // The aft edge of the loose mat leaves a varying amount of the
        // shelf exposed in front of this roll.
        constexpr V3 brow[]{
            {-.29716, .68328, -.45131}, {-.23200, .69200, -.34500},
            {-.15000, .69200, -.30300}, {-.05433, .70010, -.27655},
            { .05413, .71993, -.26146}, { .16686, .74028, -.25234},
            { .22307, .75073, -.24892}, { .30004, .76714, -.24574},
            { .36668, .77311, -.23874}, { .43225, .77013, -.22819},
            { .48415, .76714, -.22127}, { .54234, .76266, -.21856},
            { .60676, .75605, -.22441}, { .69400, .73200, -.23300},
            { .75000, .69500, -.24100}, { .76324, .59866, -.28469}};
        // Exposed depth and thickness at the turned binding, mm, at
        // stations 20% through 70% of the loft in 2.5% increments.
        constexpr V3 binding[]{
            { 9, 5.2}, {17, 5.2}, {27, 3.2}, {25, 3.8}, {11, 8.8},
            {15, 8.8}, {21, 6.8}, {24, 6.0}, {27, 5.0}, {25, 6.8},
            {23, 6.5}, {22, 6.8}, {19, 8.8}, {23, 6.8}, {26, 6.2},
            {28, 4.8}, {28, 3.5}, {25, 3.2}, {23, 3.2}, {22, 3.2},
            {21, 5.0}};
        // The exposed shelf rises slightly into the rolled front. Keep
        // the top of the binding fixed where the mat meets the shelf.
        constexpr double toe = .00018, rise = .0008, roll = .0034;
        constexpr int segments = std::size(brow) - 1;
        constexpr int across = 6 * segments;
        static_assert(std::size(brow) == std::size(seam));
        std::array<V3, std::size(brow)> gasket{}, lip{};
        for (size_t i = 0; i < gasket.size(); ++i) {
            gasket[i] = seam[i] - .004 * zenith;
            lip[i] = brow[i] + (rise - roll) * zenith;
        }
        auto edge = [&](double u, double height) {
            V3 m = .001 * spline(binding, std::clamp(40. * u - 8., 0., 20.));
            double z = toe + (m.y - toe) * height;
            return spline(brow, segments * u) + m.x * north + z * zenith;
        };
        // Survey along the windshield foot, 10% to 70% in 2% increments.
        // Drop of the rounded trim, exposed rubber, and pile lift in mm.
        constexpr V3 foot[]{
            {3.6, 16,  .8}, {2.0,  4, 1.2}, { .6,  6, 1.5}, { .3,  8, 1.0},
            {-.4,  3, 1.8}, {-.1,  8, 1.8}, { .0,  3, 3.6}, { .0,  4, 2.2},
            {-.2,  3, 2.4}, { .0,  3,  .7}, { .6,  3, 1.1}, { .6, 13,  .4},
            { .0, 26,  .3}, {-.1, 17, 1.9}, { .0,  6,  .9}, { .0, 26,  .5},
            { .2, 28,  .8}, { .4, 37,  .6}, { .1, 39, 2.8}, { .3,  4, 1.5},
            { .5,  4, 3.4}, { .1,  5, 1.4}, { .1, 16, 1.3}, { .2, 26,  .9},
            { .1, 36,  .4}, {-.1, 37, 1.5}, { .2, 38, 1.0}, { .6, 35, 1.3},
            { .5, 27, 2.0}, { .3, 10, 2.0}, { .0,  4, 2.6}};
        auto margin = [&](double u) {
            return .001 * spline(foot, std::clamp(50. * u - 5., 0., 30.));
        };
        // The bright roll sits ahead of the inner sill. Offsets in mm
        // at the windshield stations keep its leading edge aft of FS 50.
        constexpr V3 returnMm[]{
            {}, {}, {-2.5, 17, -5.6}, {-2.7, 54, -16.0},
            {1.0, 78, -21.8},  {5.5, 66, -17.4},  {7.3, 56, -14.3}, {9.8, 46, -11.1},
            {13.2, 47, -11.2}, {17.3, 51, -12.1}, {13.1, 32, -7.6}, {1.9, 4, -.9},
            {}, {}, {}, {}};
        static_assert(std::size(returnMm) == std::size(seam));
        auto seat = [&](double u) {
            return spline(seam, segments * u) + .001 * spline(returnMm, segments * u);
        };
        constexpr double beadRadius = .00325;
        auto bead = [&](double u, double v) {
            double a = v * .5 * pi;
            V3 centre = seat(u) - (.00170 + margin(u).x) * zenith;
            // Turn the circular section with the windshield at the shoulders.
            V3 tangent = unit(seat(u + .0001) - seat(u - .0001));
            V3 front = unit(cross(body.up, tangent));
            V3 high = cross(tangent, front);
            return centre + beadRadius * ((1. - std::sin(a)) * front + std::cos(a) * high);
        };
        // The centre of the upholstered deck follows the windshield
        // return. The starboard end flattens out under the receiver.
        auto reach = [&](double u, double v) {
            double side = std::clamp(10. * (u - .54), 0., 1.);
            double aft = std::clamp((6. * v - 1.) / 2.25, 0., 1.);
            auto fall = [](double x) { return 1. - x * x * (3. - 2. * x); };
            return .00092 * fall(side) * fall(aft) * spline(returnMm, segments * u);
        };
        // First full row of the underlying loft behind the cut edge.
        auto row = [](V3 a, V3 b) {
            return (b - a) / 6. - (.016 * 5. / 36.) * north;
        };
        auto mat = [&](double u) {
            V3 m = margin(u);
            V3 a = spline(gasket, segments * u), b = spline(eyebrow, segments * u);
            V3 along = row(a, b);
            return a + std::min(m.y, .84 * length(along)) * unit(along) + m.z * zenith +
                   reach(u, 0.);
        };
        parametric<Facing::VU>(CowlGasket, across, 4, bead);
        auto first = vertices.size();
        parametric<Facing::VU>(CowlGasket, across, 1, [&](double u, double v) {
            V3 a = bead(u, 1.);
            return a + v * (mat(u) - a);
        });
        // Measure the exposed rubber in roll radii for the horizon
        // test. A bias of one distinguishes the rubber from the roll.
        for (size_t i = first; i < first + across + 1; ++i) {
            auto &near = vertices[i + across + 1];
            double run = length(near.point.xyz() - vertices[i].point.xyz());
            vertices[i].coordinates.z = 1.f;
            near.coordinates.z = float(1. + run / beadRadius);
        }
        // The narrow retainer beds into the roll around its perimeter.
        // The stud head shows on the rubber behind the curl.
        constexpr double stud = .351;
        parametric<Facing::VU>(CowlGasket, 10, 4, [&](double u, double v) {
            double x = 2. * u - 1.;
            double y = 1. - x * x;
            double lift = .00108 * y * y * (4. * v * (1. - v)) - .00016;
            return bead(stud + .009 * x, v) + lift * zenith;
        });
        constexpr double shank = .346;
        auto screw = (bead(shank, 1.) + mat(shank)) * .5;
        pin(screw, {-.21, -.29, 1.}, .004, .36f, .092f);
        // A short folded return over the rounded trim at the windscreen
        // foot. The stations follow the bend in millimetres from its seat.
        constexpr V3 keeper[]{{-3.1, 1.0, .1}, {-.9, -1.6, .9}, {1.8, -4.1, 3.2},
                              {4.7, -6.5, 6.4}, {6.1, -8.0, 10.1}};
        // Include the narrow leg visible beneath the raised fold.
        const V3 base = seat(9. / segments);
        auto fold = [&](double u, double v) {
            V3 p = spline(keeper, 4. * u);
            double t = 2. * v - 1.;
            return base + .001 * (p + 2.6 * t * north + .28 * t * t * (east - zenith));
        };
        parametric<Facing::UV>(CowlGasket, 12, 4, fold);
        parametric<Facing::VU>(CowlGasket, 12, 1, [&](double u, double v) {
            return fold(u, 0.) - .00125 * v * zenith;
        });

        // Keep the deck support beneath the radio. The last third rises
        // toward the binding where the mat passes onto the overhang.
        parametric<Facing::VU>(Felt, across, 6, [&](double u, double v) {
            auto a = spline(gasket, segments * u), b = spline(eyebrow, segments * u);
            double bend = std::max(0., v * 3. - 2.);
            if (v < 1. / 6.) {
                V3 end = a + row(a, b) + reach(u, 1. / 6.);
                V3 start = mat(u);
                return start + (6. * v) * (end - start);
            }
            return a + (b - a) * v - .016 * v * (1. - v) * north +
                   (edge(u, 1.) - b) * (bend * bend) + reach(u, v);
        });
        first = vertices.size();
        parametric<Facing::VU>(PanelLip, across, 1,
                               [&](double u, double v) { return edge(u, 1. - v); });
        for (size_t i = first; i < vertices.size(); ++i) {
            vertices[i].coordinates.z = 1.f;
        }
        first = vertices.size();
        parametric<Facing::VU>(PanelLip, across, 6, [&](double u, double v) {
            auto p = spline(brow, segments * u) + rise * zenith;
            if (v < .5) {
                auto a = edge(u, 0.);
                return a + (p + roll * north - a) * (2. * v);
            }
            // Around the corner of the brow the tangent nearly parallels the
            // little quarter circle. Space the three steps evenly in normal
            // angle. At arc angle a the normal is cos(a)*top + sin(a)*front
            // before normalization, so invert the spherical interpolation.
            double t = segments * u;
            auto along = spline(brow, t + .001) - spline(brow, t - .001);
            auto top = cross(along, north), front = cross(along, zenith);
            double turn = std::acos(std::clamp(dot(unit(top), unit(front)), -1., 1.));
            double s = v * 2. - 1.;
            double angle = std::atan2(length(top) * std::sin(s * turn),
                                      length(front) * std::sin((1. - s) * turn));
            return p + roll * ((1. - std::sin(angle)) * north + (std::cos(angle) - 1.) * zenith);
        });
        // Offset to the top of the hem for tracing the light ray.
        for (size_t i = first; i < vertices.size(); ++i) {
            V3 d = edge(vertices[i].coordinates.x, 1.) - vertices[i].point.xyz();
            vertices[i].coordinates = pack({d.y, d.z, 0.});
        }
        slide();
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

    // The local pressings are measured in mm from the top left fold.
    // X is right, Y is down the face, Z runs into the case.
    void compass() {
        using vec3 = V3;
#include "../shaders/traveler_compass.inc"
        const Axes frame{dialRight, dialForward, dialUp};
        const V3 origin = station(1680, 77, .623);
        auto map = [&](V3 p) { return frame.world({p.x, p.z, -p.y}); };
        auto at = [&](V3 p) { return origin + .001 * map(p); };
        auto corner = [&](V3 p, int part, V3 normal) {
            return Vertex{pack(at(p), part), pack(map(normal)), pack(p)};
        };
        auto sheet = [&](int part, V3 a, V3 b, V3 c, V3 d) {
            V3 n = unit(cross(b - a, d - a));
            quad(corner(a, part, n), corner(b, part, n), corner(c, part, n),
                 corner(d, part, n));
        };

        // A pressed black front with a real, recessed opening. Each
        // meridian continues through the rolled reveal to the glass.
        constexpr double width = 87.1, top = 14.55, bottom = 85., depth = 61.5;
        constexpr V3 centre{41.15, 50.8, 1.35};
        constexpr int columns = 24, along = 18, count = 2 * (columns + along);
        auto left = [](double z) { return -.4 - .010 * z; };
        auto lower = [&](int i, bool back = false) {
            double u = .5 - .5 * std::cos(i * pi / columns);
            double s = 2. * u - 1.;
            double x = left(bottom) + (width - left(bottom)) * u;
            if (back) {
                double d = std::max(0., 6.6 - (width - left(bottom)) * std::min(u, 1. - u));
                return V3{x, 83.1 + std::sqrt(6.6 * 6.6 - d * d), depth};
            }
            return V3{x, bottom + 19.86 * (1. - s * s) * (1. + .22 * s * s), 0.};
        };
        auto outline = [&](int i) -> V3 {
            if (i <= columns) {
                return {left(0.) + (width - left(0.)) * i / columns, 0., 0.};
            }
            if (i <= columns + along) {
                return {width, bottom * (i - columns) / along, 0.};
            }
            if (i <= 2 * columns + along) {
                return lower(2 * columns + along - i);
            }
            double y = bottom * (count - i) / along;
            return {left(y), y, 0.};
        };
        auto centreIndex = startOfBlock(1 + count);
        vertices.push_back({pack(at(centre), CompassFace), pack(-dialForward), {}});
        std::array<V3, count> rim;
        for (int i = 0; i < count; ++i) {
            V3 p = outline(i);
            V3 dir = unit({p.x - centre.x, p.y - centre.y, 0.});
            rim[i] = centre + dialOpening * dir;
            auto polar = pack({std::atan2(dir.x, -dir.y) / (2 * pi), dialOpening, 0.});
            vertices.push_back({pack(at(rim[i]), CompassFace), pack(-dialForward), polar});
            indices.insert(indices.end(),
                           {uint16_t(centreIndex), uint16_t(centreIndex + 1 + (i + 1) % count),
                            uint16_t(centreIndex + 1 + i)});
        }
        for (int i = 0; i < count; ++i) {
            int k = (i + 1) % count;
            auto bevel = [&](V3 p) {
                V3 b = centre + (p - centre) * (37.5 / dialOpening);
                return V3{b.x, b.y, 0.};
            };
            V3 a = bevel(rim[i]), b = bevel(rim[k]);
            sheet(CompassCase, outline(i), a, b, outline(k));
            sheet(CompassCase, a, rim[i], rim[k], b);
        }

        // Two folded sides, a closed back and the curved underside.
        // Over the top of the case there is air under the sun shield.
        for (int i = 0; i < columns; ++i) {
            V3 a = lower(i), b = lower(i + 1);
            V3 c = lower(i, true), d = lower(i + 1, true);
            sheet(CompassBase, a, c, d, b);
            auto ridge = [&](double x) {
                double u = (x - left(bottom)) / (width - left(bottom));
                return V3{left(top) + u * (width - left(top)), top, depth};
            };
            sheet(CompassSide, ridge(c.x), ridge(d.x), d, c);
        }
        V3 lt{left(top), top, 0.}, rt{width, top, 0.};
        V3 lb = lower(0), rb = lower(columns), rear{0., 0., depth};
        sheet(CompassSide, lt, lt + rear, lower(0, true), lb);
        sheet(CompassSide, rt, rb, lower(columns, true), rt + rear);
        sheet(CompassCase, lt, rt, rt + rear, lt + rear);

        // A thin, turned-up top, retaining strip, shock mount and lower
        // compensator block. Keep their support when viewed from behind.
        V3 forward = unit(frame.forward + .019 * frame.up);
        Axes hood{frame.right, forward, cross(frame.right, forward)};
        stock(CompassShade, {at({43.3, -.32, 32.7}), hood, {.0438, .033, .00039}, .00024},
              .061f);
        stock(CompassShade, {at({43., 93.3, 32.}), frame, {.01335, .02355, .0079}, .0031},
              .076f);

        // Flexure of the overhead mount. Sweep a bent strap into the
        // liner and return its bottom end through the hood.
        constexpr V3 strap[]{{18., -26., -52.},  {18., -13., -12.},  {18., -10., 0.},
                             {18., -7.2, .5},    {18.5, -6.5, 2.4},  {19.4, -5.7, 5.8},
                             {19.55, -5.5, 11.}, {19.55, -5.2, 14.}, {18., .4, 17.}};
        V3 span{60., 0., 0.}, gauge{0., -1.6, .3};
        size_t first = vertices.size();
        for (size_t i = 1; i < std::size(strap); ++i) {
            V3 a = strap[i - 1], b = strap[i];
            V3 c = a + gauge, d = b + gauge;
            sheet(CompassShade, a, b, b + span, a + span);
            sheet(CompassShade, c, c + span, d + span, d);
            sheet(CompassShade, a, c, d, b);
            sheet(CompassShade, a + span, b + span, d + span, c + span);
        }
        for (V3 end : {strap[0], strap[std::size(strap) - 1]}) {
            sheet(CompassShade, end, end + span, end + span + gauge, end + gauge);
        }
        for (size_t i = first; i < vertices.size(); ++i) {
            vertices[i].coordinates.z = .014f;
        }

        auto fold = [&](V3 a, V3 b, double radius, double finish) {
            bead(at(a), at(b), radius * .001, finish);
        };
        fold(outline(0), lb, .66, 1.01);
        fold(outline(columns), rb, .69, 1.1);
        fold({-.41, -1.26, 65.5}, outline(0), .52, .83);
        fold(lt + rear, lower(0, true), .69, .79);
        fold(lt, lt + rear, .87, .83);
        fold(lb, lower(0, true), 1., .20);
        fold({30.25, 89., 54.95}, {30.25, 98.5, 54.95}, .82, .38);
        fold({30.25, 98.5, 54.95}, {30.7, 100.4, 54.}, .80, .22);
        fold({30.7, 100.4, 54.}, {30.7, 100.4, 19.}, .86, .032);
        // Dark pan heads around the aperture. One of the compensator
        // screws reflects a bright point in the pilot recording.
        auto screw = [&](double x, double y) {
            constexpr int sides = 12;
            auto hub = startOfBlock(sides + 1);
            vertices.push_back({pack(at({x, y, -.51}), CompassCase), pack(-dialForward),
                                {0.f, 0.f, -.51f}});
            for (int i = 0; i < sides; ++i) {
                double t = 2 * pi * i / sides;
                V3 p{1.7 * std::cos(t), 1.7 * std::sin(t), -.01};
                V3 n = unit(map(p) - 3. * dialForward);
                vertices.push_back({pack(at(V3{x, y, 0.} + p), CompassCase), pack(n), pack(p)});
                indices.insert(indices.end(),
                               {uint16_t(hub), uint16_t(hub + 1 + (i + 1) % sides),
                                uint16_t(hub + 1 + i)});
            }
        };
        for (double x : {-33.9, 33.9}) {
            for (double y : {-33.9, 33.9}) {
                screw(centre.x + x, centre.y + y);
            }
        }
        screw(35.6, 100.1);
        button(at({50.8, 100.1, 0.}), .00162, -dialForward);

        static constexpr V3 cap[]{station(1591, -10, .567), station(1615, 21, .574),
                                  station(1653, 22, .578),  station(1690, 35, .581),
                                  station(1712, 32, .582),  station(1732, 45, .583),
                                  station(1894, 40, .584),  station(2006, 22, .574)};
        // The socket bears on a moulded return above the glass. Roll the
        // pad back into the liner on all three hidden edges. Extending a
        // flat sheet up to the roof cut across the curved bow.
        size_t start = vertices.size();
        parametric(Headliner, 42, 12, [&](double u, double v) {
            V3 edge = spline(cap, u * (std::size(cap) - 1));
            double across = std::min({1., 5. * u, 5. * (1. - u)});
            double inset = .041 * across * (4. * v * (1. - v));
            return edge + zenith * (.069 * v) + north * (.008 * v - inset);
        });
        for (size_t i = start; i < vertices.size(); ++i) {
            // Height above the lower edge of the moulding, in metres.
            auto &uv = vertices[i].coordinates;
            uv.z = .069f * uv.y;
        }
        // Rolled upper clamp, retaining wire and the shoulder of its shoe.
        auto bolt = station(1708, 41, .589);
        auto tab = station(1694, 48, .614);
        bead(tab, bolt, .00110, 1.);
        bead(bolt, at(strap[1]), .00112, .58);
        bead(tab, at({19., -12., -3.}), .00110, .25);
        auto rightFoot = at({86.7, -9., -5.});
        bead(rightFoot, at(outline(columns)), .00066, .045);
        bead(at({77., -11.8, -3.}), rightFoot, .00085, .42);
    }

    void receiver() {
        // The rotor shadow constrains the port side independently of
        // the eye survey. Build the casing and its shadow in one frame.
        using vec3 = V3;
#include "../shaders/traveler_receiver.inc"
        const Axes axes{radioRight, radioForward, radioUp};
        const auto [width, length, height] = radioSize;
        auto at = [&](double x, double toward, double down) {
            return radioCorner + axes.world({x, -toward, -down});
        };
        // A rolled extrusion. The shallow return at the back is silver,
        // the wider chamfer at the front carries the smoked cover.
        struct Station {
            double toward, inset, angle;
        };
        const Station rings[]{{0., .0017, -.5 * pi},
                              {.0004, .00052, -.25 * pi},
                              {.0017, 0., 0.},
                              {length - .0043, 0., 0.},
                              {length - .0032, .0002, .14 * pi},
                              {length - .0004, .0030, .30 * pi},
                              {length, .0038, .5 * pi}};
        constexpr int steps = 14;
        constexpr int count = 2 * (steps + 1);
        auto rim = [&](Station s, int k, int part) {
            k %= count;
            double sign = k <= steps ? 1. : -1.;
            double theta = pi * (k % (steps + 1) / double(steps) - .5);
            double ca = sign * std::cos(theta), sa = sign * std::sin(theta);
            double w = radioRadius - s.inset, h = .5 * height - s.inset;
            double x = width * .5 + sign * (.5 * width - radioRadius) + w * ca;
            double z = .5 * height + h * sa;
            auto edge = unit(h * ca * radioRight - w * sa * radioUp);
            auto n = std::cos(s.angle) * edge - std::sin(s.angle) * radioForward;
            return Vertex{
                pack(at(x, s.toward, z), part), pack(n),
                pack({z / height, part == ReceiverFace ? x / width : s.toward / length, 0.})};
        };
        for (int k = 0; k < count; ++k) {
            for (size_t j = 1; j < std::size(rings); ++j) {
                int part = j > 3 ? ReceiverFace
                                 : (k > steps && k + 1 < count ? ReceiverSide : ReceiverTop);
                auto a = rings[j - 1], b = rings[j];
                quad(rim(a, k, part), rim(b, k, part), rim(b, k + 1, part), rim(a, k + 1, part));
            }
        }
        for (bool front : {false, true}) {
            int part = front ? ReceiverFace : ReceiverTop;
            auto end = front ? rings[std::size(rings) - 1] : rings[0];
            size_t first = startOfBlock(count + 1);
            vertices.push_back({pack(at(.5 * width, end.toward, .5 * height), part),
                                pack(front ? -radioForward : radioForward),
                                {.5f, .5f}});
            for (int k = 0; k < count; ++k) {
                vertices.push_back(rim(end, k, part));
                auto a = uint16_t(first + 1 + k), b = uint16_t(first + 1 + (k + 1) % count);
                if (front)
                    std::swap(a, b);
                indices.insert(indices.end(), {uint16_t(first), a, b});
            }
        }
        size_t fittings = vertices.size();
        stock(ReceiverPad, {at(.0615, .034, height + .005), axes, {.043, .020, .0066}, .0031});

        // The stamped lid narrows toward the lamps. Transform the fillet
        // normals with the same varying width as the shoulder.
        Fillet lid{at(.0619, .043, 0.), axes, {.050, .036, .0042}, .004};
        lid.surface([&](auto a, auto b, auto c, auto d) {
            auto vertex = [&](Fillet::Sample s) {
                double taper = .82 + 5. * s.local.y;
                auto p = s.position + ((taper - 1.) * s.local.x) * radioRight
                         - .75 * s.local.z * radioUp;
                auto nx = dot(s.normal, radioRight) / taper;
                auto n = s.normal + nx * ((1. - taper) * radioRight - 5. * s.local.x * radioForward)
                         + 3. * dot(s.normal, radioUp) * radioUp;
                return Vertex{pack(p, ReceiverTop), pack(unit(n)), {}};
            };
            quad(vertex(a), vertex(b), vertex(c), vertex(d));
        });
        stock(ReceiverTop, {at(.0619, .070, -.001), axes, {.021, .0037, .00048}, .0004});

        // The blade folds across the rear edge. Its hinge rises out of
        // a tapered fairing, tallest at the axle.
        V3 pivot = at(paddlePivot.x, paddlePivot.y, paddlePivot.z);
        constexpr V3 fairing[]{{.0044, .0051, .001}, {.006, .0093, .0046},
                               {.008, .0103, .0057}, {.011, .0101, .0052},
                               {.018, .0088, .0038}, {.026, .0067, .0025},
                               {.034, .0037, .0014}, {.038, .0012, .0006}};
        parametric<Facing::VU>(ReceiverTop, 12, 14, [&](double u, double v) {
            auto q = spline(fairing, v * (std::size(fairing) - 1));
            double a = pi * (u - .5);
            return at(paddlePivot.x + q.y * std::sin(a), q.x, .0001 - q.z * std::cos(a));
        });
        const V3 stem = unit(radioUp - paddleSlope * radioRight);
        const Axes fold{cross(radioForward, stem), radioForward, stem};
        Fillet paddle{pivot + paddleHalf.z * stem, fold, paddleHalf, .00188};
        paddle.surface<2>([&](auto a, auto b, auto c, auto d) {
            auto sample = [&](Fillet::Sample s) {
                return Vertex{pack(s.position, Aerial), pack(s.normal),
                              pack({s.local.x, .5 + .5 * s.local.z / paddleHalf.z, 0.})};
            };
            quad(sample(a), sample(b), sample(c), sample(d));
        });

        // Strain relief, retaining strap and the free loop over the felt.
        // Keep all supports in the case frame so they follow a remount.
        stock(ReceiverPad, {at(plugCentre.x, plugCentre.y, plugCentre.z), axes, plugHalf, .0018});
        V3 loop[]{at(.025, .031, .040),      at(-.003, .016, .03955),  at(-.0171, .0007, .03465),
                  at(-.0233, -.0048, .0326), at(-.026, -.0047, .0288), at(-.0266, -.0013, .0254),
                  at(-.025, .0061, .0231),   at(-.023, .0125, .0218),  at(-.0141, .0206, .02075),
                  at(-.006, .024, .0195)};
        V3 strap[]{at(-.005, .027, .0194), at(-.006, .036, .0203),   at(-.008, .049, .0267),
                   at(-.0067, .0609, .0309), at(-.0003, .0641, .0354), at(.024, .054, .039)};
        // Sweep one continuous skin through the boot and ferrule. The
        // tangents here stay clear of the vertical, including in the bend.
        auto jacket = [&](Profile path, int begin, int end, int part, auto radius) {
            size_t first = vertices.size();
            auto along = [&](double u) { return begin + u * (end - begin); };
            parametric(part, (end - begin) * 6, 12, [&](double u, double v) {
                double t = along(u), angle = 2. * pi * v;
                auto axis = unit(spline(path, t + .001) - spline(path, t - .001));
                auto side = unit(cross(axis, radioUp));
                auto radial = std::cos(angle) * side + std::sin(angle) * cross(side, axis);
                return spline(path, t) + radius(t) * radial;
            });
            // Unlike a sheet the far half of the tube faces away.
            for (size_t i = first; i < vertices.size(); ++i) {
                auto &v = vertices[i];
                auto radial = v.point.xyz() - spline(path, along(v.coordinates.x));
                if (dot(radial, v.normal.xyz()) < 0.)
                    v.normal = pack(-v.normal.xyz());
                if (part == RolledEdge)
                    v.coordinates.z = 1.f;
            }
        };
        auto relief = [](double t) {
            double boot = std::clamp(t - 2.8, 0., 1.);
            double band = std::clamp(2. * (1.35 - std::abs(t - 7.)), 0., 1.);
            return .00095 + .0022 * boot + .00148 * band;
        };
        jacket(loop, 0, 6, ReceiverPad, relief);
        jacket(loop, 6, 8, RolledEdge, relief);
        jacket(loop, 8, 9, ReceiverPad, relief);
        jacket(strap, 0, 5, ReceiverPad, [](double) { return .00219; });

        // The pad sinks into a few millimetres of pile. Project the
        // rubber and lead onto the actual felt once at assembly. The
        // second coordinate measures the depth below the pile surface.
        for (size_t j = fittings; j < vertices.size(); ++j) {
            auto &v = vertices[j];
            if (v.point.w == ReceiverPad)
                v.coordinates = pack({v.point.x, -.10, 0.});
        }
        for (size_t i = 0; i < indices.size(); i += 3) {
            auto &a = vertices[indices[i]].point;
            if (a.w != Felt || std::abs(a.x - radioCorner.x) > .21 ||
                std::abs(a.y - radioCorner.y) > .17)
                continue;
            auto b = vertices[indices[i + 1]].point.xyz() - a.xyz();
            auto c = vertices[indices[i + 2]].point.xyz() - a.xyz();
            auto normal = cross(b, c);
            auto den = dot(normal, radioUp);
            if (std::abs(den) < 1.e-12)
                continue;
            auto u = cross(c, radioUp) / den;
            auto w = cross(radioUp, b) / den;
            for (size_t j = fittings; j < vertices.size(); ++j) {
                auto &v = vertices[j];
                if (v.point.w != ReceiverPad)
                    continue;
                auto p = v.point.xyz() - a.xyz();
                double x = dot(p, u), y = dot(p, w);
                if (x >= 0. && y >= 0. && x + y <= 1.)
                    v.coordinates.y = float(-dot(p, normal) / den);
            }
        }
    }

    // The port post continues down below the traced part of the window.
    // Retain every sample on all three boundaries for its mouldings.
    static_assert(Gasket == 0 && FrameLiner == 1 && Reveal == 2);
    std::array<std::vector<Vertex>, 3> postProfiles;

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
        size_t indexOffset = sizeof(layout) + size_t(layout.count) * sizeof(Point);
        if (std::memcmp(layout.key, "EFR1", 4) || layout.count > 65535 ||
            layout.seats > layout.count || layout.count - layout.seats < 4 || !layout.faces ||
            indexOffset + size_t(layout.faces) * 3 * sizeof(uint16_t) != bytes.size()) {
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
            table[i] = {pack(pos, FrameLiner), pack(n), {p.pad}};
        }
        // EFR1 lists the perimeter first, in order (header.py). Find the
        // two short edges by their shared stations. The port end continues
        // up alongside the cambered upholstery.
        auto stationAt = [&](V3 p) -> size_t {
            for (size_t i = 0; i < layout.seats; ++i) {
                if (norm2(table[i].point.xyz() - p) < 1.e-12) {
                    return i;
                }
            }
            throw std::runtime_error("Missing liner seam");
        };
        auto flange = stationAt(std::end(survey::flange)[-1]);
        V3 pad = survey::pad[0], port = survey::trim[std::size(survey::side) - 1];
        auto a = stationAt(pad), b = stationAt(port), end = stationAt(survey::trim[0]);
        if (!(0 < flange && flange < a && a < b && b < end)) {
            throw std::runtime_error("Invalid liner outline");
        }
        constexpr int steps = 6;
        auto edge = [&](double v) {
            return pad + v * (survey::top[0] - pad) - north * (.012 * 4. * v * (1. - v));
        };
        for (int j = 1; j <= steps; ++j) {
            double v = double(j) / steps;
            V3 p = edge(v);
            V3 n = unit(cross(p - port, edge(v + .001) - edge(v - .001)));
            table.push_back({pack(p, FrameLiner), pack(n)});
        }
        // The narrow rolled rim has a physical width even where the sheet
        // flares out along the post. Measure from the two actual openings.
        auto fromEdge = [&](V3 p, size_t i, size_t last) {
            V3 best = p - table[i].point.xyz();
            for (; i < last; ++i) {
                V3 r = p - table[i].point.xyz();
                V3 d = table[i + 1].point.xyz() - table[i].point.xyz();
                double f = std::clamp(dot(r, d) / std::max(1.e-12, norm2(d)), 0., 1.);
                if (norm2(r - d * f) < norm2(best)) {
                    best = r - d * f;
                }
            }
            return best;
        };
        constexpr double angle[]{.38, .25, -.28, .44};
        for (size_t i = 0; i < table.size(); ++i) {
            auto &v = table[i];
            V3 p = v.point.xyz();
            auto radial = fromEdge(p, 0, flange);
            v.coordinates.y = float(length(radial));
            v.coordinates.w = float(length(fromEdge(p, b, end)));
            double near = .05 * .05;
            for (size_t j = 0; j < std::size(angle); j++) {
                near = std::min(near, norm2(p - table[layout.seats + j].point.xyz()));
            }
            v.coordinates.z = float(std::sqrt(near));
            // Shallow formed rib along the upright. A quartic section
            // meets the sheet tangentially and dies away at the bolt land.
            // Keep every surveyed boundary and all four flat seats fixed.
            constexpr double width = .021;
            double t = (v.coordinates.y - width) / width;
            if (i < layout.seats || i >= layout.count || std::abs(t) >= 1.) {
                continue;
            }
            auto gate = [](double x) { return std::clamp(x, 0., 1.); };
            double h = .0012 * gate((.130 - p.z) / .064) * gate((v.coordinates.z - .006) / .020) *
                       gate((std::min(v.coordinates.x, v.coordinates.w) - .005) / .022);
            if (h > 0.) {
                double f = 1. - t * t;
                V3 n = v.normal.xyz();
                V3 across = unit(radial - n * dot(radial, n));
                v.point = pack(p + (h * f * f) * n, FrameLiner);
                v.normal = pack(unit(n + (4. * h * t * f / width) * across));
            }
        }
        postProfiles[FrameLiner].push_back(table[0]);
        for (size_t i = layout.seats; i > end; --i) {
            postProfiles[FrameLiner].push_back(table[i - 1]);
        }
        auto first = startOfBlock(table.size());
        vertices.insert(vertices.end(), table.begin(), table.end());
        for (size_t i = indexOffset; i < bytes.size(); i += 2) {
            uint16_t index;
            std::memcpy(&index, bytes.data() + i, sizeof(index));
            if (index >= layout.count) {
                throw std::runtime_error("Invalid liner face");
            }
            indices.push_back(uint16_t(first + index));
        }
        // Split the first triangle of the return along every subdivision
        // of the post. This replaces a single long edge over the joint.
        for (size_t i = a; i < b; ++i) {
            indices.insert(indices.end(), {uint16_t(first + i), uint16_t(first + i + 1),
                                           uint16_t(first + layout.count)});
        }
        for (size_t j = layout.count + 1; j < table.size(); ++j) {
            indices.insert(indices.end(),
                           {uint16_t(first + b), uint16_t(first + j), uint16_t(first + j - 1)});
        }
        for (size_t i = 0; i < std::size(angle); ++i) {
            const auto &seat = table[layout.seats + i];
            fitting(seat, angle[i], i == 0);
        }
    }

    // Two rounded sealing beads, separated by the web pressed to the
    // windshield bow. Fraction of the seat width and lift in metres.
    template <Facing side = Facing::UV> void arch(Profile a, Profile b) {
        constexpr V3 section[]{{0., 0.},      {.067, .0008}, {.18, .0024},  {.30, .00335},
                               {.38, .00310}, {.46, .00165}, {.53, .0011},  {.61, .0020},
                               {.73, .00365}, {.82, .00345}, {.91, .00205}, {.97, .00055},
                               {1., 0.}};
        constexpr int steps = std::size(section) - 1;
        const int segments = int(a.size()) - 1, width = 5 * segments;
        // The socket turns from a horizontal bow to nearly vertical
        // uprights. Lift along its normal, including on the far post
        // where the socket itself faces roughly across the aircraft.
        std::vector<V3> lift(a.size());
        for (int i = 0; i <= segments; ++i) {
            int j = std::max(0, i - 1), k = std::min(segments, i + 1);
            V3 along = (a[k] - a[j]) + (b[k] - b[j]);
            lift[i] = unit(cross(along, b[i] - a[i]));
            if constexpr (side == Facing::VU) {
                lift[i] = -lift[i];
            }
        }
        if constexpr (side == Facing::VU) {
            // Both pieces terminate on the last survey section.
            constexpr int end = std::size(survey::seal) - 1;
            V3 along = (survey::seal[end] - survey::seal[end - 1]) +
                       (survey::flange[end] - survey::flange[end - 1]);
            lift.back() = unit(cross(along, b.back() - a.back()));
        }
        size_t first = vertices.size();
        auto surface = [&](double u, double v) {
            auto p = spline(a, u * segments), q = spline(b, u * segments);
            auto h = spline(section, v * steps);
            // The feather edge of the bond just covers the glass seat.
            p -= unit(q - p) * .00013;
            return p + h.x * (q - p) + unit(spline(lift, u * segments)) * h.y;
        };
        parametric<side>(Gasket, width, steps, surface);
        for (int i = 0; i <= width; ++i) {
            auto at = [&](int j) -> Vertex & { return vertices[first + j * (width + 1) + i]; };
            auto edge = at(0).point.xyz();
            for (int j = 0; j <= steps; ++j) {
                auto &v = at(j);
                // Locally extrude the section along the tangent. On the
                // projected hemisphere each half admits c = cos(horizon)
                // of a uniform source and c^3 of one weighted by squared
                // transverse direction (daylight crossing the seat).
                double u = double(i) / width, t = double(j) / steps;
                auto along =
                    unit(surface(std::min(1., u + .0001), t) - surface(std::max(0., u - .0001), t));
                double horizon[2]{};
                for (int k = 0; k <= steps; ++k) {
                    if (k == j) {
                        continue;
                    }
                    auto d = at(k).point.xyz() - v.point.xyz();
                    auto r = unit(d - along * dot(d, along));
                    horizon[k > j] = std::max(horizon[k > j], dot(v.normal.xyz(), r));
                }
                auto visible = [](double s) {
                    double c2 = std::max(0., 1. - s * s);
                    return std::sqrt(c2) * (.55 + .45 * c2);
                };
                v.normal.w = float(edge.x);
                v.coordinates =
                    pack({.5 * (visible(horizon[0]) + visible(horizon[1])), section[j].x, edge.y},
                         edge.z);
                if (side == Facing::UV && i == 0) {
                    postProfiles[Gasket].push_back(v);
                }
            }
        }
    }

    static constexpr int railSteps = 12;

    // Two short folded retainers overlap the acrylic at the turn into
    // the roof rail. Measure the long exposed edge from the moving eye.
    void retainingTab(V3 a, V3 b, double span, bool folded) {
        V3 along = unit(a - b);
        V3 outside = unit(cross(along, zenith));
        V3 lift = unit(cross(outside, along) - .16 * outside);
        V3 face = cross(along, lift);
        // The corners have a wider bend radius in the plane of the
        // stamping than across the 1.44 mm stock. Transform normals
        // with the reciprocal stretch. The sign of the half-length
        // marks the fold and negative width identifies the stamped
        // stock on the same material. Local coordinates are in mm.
        Fillet tab{(a + b) * .5 + lift * (.0005 * span - .0004), {face, along, lift},
                   {.0018, .5 * length(a - b), .0005 * span}, .0013};
        constexpr double scale = .00072 / .0018;
        auto vert = [&](Fillet::Sample s) {
            V3 pos = s.position + face * ((scale - 1.) * s.local.x);
            V3 n = unit(s.normal + face * ((1. / scale - 1.) * dot(face, s.normal)));
            return Vertex{pack(pos, Reveal), pack(n),
                          {float(s.local.y * 1000.), float((s.local.z + tab.half.z) * 1000.),
                           float(tab.half.y * (folded ? 1000. : -1000.)), float(-span)}};
        };
        tab.surface<2>(
            [&](auto p, auto q, auto r, auto s) { quad(vert(p), vert(q), vert(r), vert(s)); });
    }

    // A folded light-alloy lip over felt. The shoulder turns outward
    // below the canopy and its return flattens under the aft rail.
    template <Facing side> void rebate(Profile opening, Profile trim) {
        constexpr V3 folds[]{
            {0., 0.},   {.20, .37}, {.12, .23}, {.16, .43}, {.23, .62},
            {.25, .48}, {.23, .58}, {.21, .87}, {.18, 1.18}, {.15, 1.42},
            {.13, 1.60}, {.07, 1.24}, {0., 0.}};
        static_assert(std::size(folds) == railSteps + 1);
        int count = int(opening.size()) - 1;
        std::vector<V3> lift(opening.size());
        for (int i = 0; i <= count; ++i) {
            V3 tangent = opening[std::min(count, i + 1)] - opening[std::max(0, i - 1)];
            lift[i] = unit(cross(tangent, trim[i] - opening[i]));
            if constexpr (side == Facing::VU) {
                lift[i] = -lift[i];
            }
        }
        auto ease = [](double x) {
            x = std::clamp(x, 0., 1.);
            return x * x * (3. - 2. * x);
        };
        // A short interruption in the polished edge at the elbow.
        auto elbow = spline(opening, 7.63);
        auto joint = [&](V3 a) {
            double gap = length(a - elbow);
            return ease((gap - .0013) / .0023);
        };
        auto start = vertices.size();
        parametric<side>(Reveal, 5 * count, railSteps, [&](double u, double v) {
            V3 a = spline(opening, u * count), b = spline(trim, u * count);
            V3 shape = spline(folds, v * railSteps);
            double turn = ease((a.z - .046) / .044);
            double flange = ease((a.z - .074) / .026);
            double h = std::lerp(shape.x, shape.y, turn);
            h *= std::lerp(joint(a), 1., ease((v - .16) / .17));
            h *= (1. + .85 * flange * ease((v - .52) / .31)) * ease((1. - u) * 18.);
            return a + v * (b - a) - north * (.004 * v * (1. - v)) +
                   unit(spline(lift, u * count)) * (.001 * h);
        });
        for (int i = 0; i <= 5 * count; ++i) {
            V3 base = vertices[start + i].point.xyz();
            double w = length(vertices[start + railSteps * (5 * count + 1) + i].point.xyz() - base);
            for (int j = 0; j <= railSteps; ++j) {
                auto &q = vertices[start + j * (5 * count + 1) + i].coordinates;
                q.x = float(w);
                q.z = float(base.z);
                q.w = float(joint(base));
            }
        }
        if constexpr (side == Facing::VU) {
            for (int j = railSteps; j >= 0; --j) {
                postProfiles[Reveal].push_back(vertices[start + j * (5 * count + 1)]);
            }
        }
    }

    void post(int part, V3 a, V3 b) {
        const auto &edge = postProfiles[part];
        const int width = int(edge.size()) - 1;
        std::vector<V3> from, to;
        auto span = edge.back().point.xyz() - edge.front().point.xyz();
        for (int j = 0; j <= width; ++j) {
            // Taper the existing section into its socket at the sill.
            double t = part == Gasket ? edge[j].coordinates.y : double(j) / width;
            auto p = edge[j].point.xyz();
            from.push_back(p);
            to.push_back(a + t * (b - a) + .65 * (p - edge.front().point.xyz() - t * span));
        }
        // Carry the four incoming tangents round the bend. The lower
        // run becomes nearly straight as it enters the sill socket.
        auto tangent = [](Profile line) { return unit(line[0] - line[1]); };
        V3 down[]{tangent(survey::seal), tangent(survey::flange), tangent(survey::trim),
                  tangent(survey::side)};
        auto surface = [&](double u, double v) {
            V3 p = spline(from, u * width), q = spline(to, u * width);
            V3 d = unit((1. - u) * down[part] + u * down[part + 1]);
            double t = v * (.25 + .75 * v), k = (1. - t) * (1. - t);
            return p + t * ((q - p) + k * k * (length(q - p) * d - (q - p)));
        };
        size_t first = vertices.size();
        // Keep the chord error below a quarter millimetre around the knee.
        constexpr int count = 14;
        if (part == FrameLiner) {
            // The fitted liner has its inside normals opposite the
            // winding. Continue the oriented surface through this seam.
            parametric<Facing::VU>(part, width, count, surface);
        } else {
            parametric<Facing::UV>(part, width, count, surface);
        }
        for (int h = 0; h <= count; ++h) {
            auto row = first + h * (width + 1);
            auto p = vertices[row].point.xyz(), q = vertices[row + width].point.xyz();
            for (int j = 0; j <= width; ++j) {
                auto &v = vertices[row + j];
                if (!h) {
                    v = edge[j];
                    continue;
                }
                auto uv = edge[j].coordinates;
                if (part == Gasket) {
                    v.normal.w = float(p.x);
                    v.coordinates = {uv.x, uv.y, float(p.y), float(p.z)};
                } else if (part == FrameLiner) {
                    v.normal = pack(-v.normal.xyz());
                    auto pos = v.point.xyz();
                    v.coordinates = {uv.x, float(length(pos - p)), uv.z, float(length(pos - q))};
                } else {
                    v.coordinates = {float(length(q - p)), uv.y, float(q.z), 1.f};
                }
            }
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
        // The turned lip at the elbow follows the upper aperture. Keep
        // its measured plane independent of the lower post curvature.
        V3 pane = survey::lipNormal;
        auto lip = std::to_array(side);
        for (size_t i = 1; i + 1 < lip.size(); ++i) {
            V3 tangent = side[i + 1] - side[i - 1];
            double width = .0015 * std::clamp((side[i].z - .038) / .032, 0., 1.);
            lip[i] = side[i] + width * unit(cross(tangent, pane));
        }
        rebate<Facing::VU>(lip, Profile(trim).first(lip.size()));
        retainingTab({-.20883, .36750, .07595}, {-.20580, .30891, .07995}, 5.5, true);
        retainingTab({-.20520, .28180, .08195}, {-.20607, .25648, .08380}, 6.7, false);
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
