#include "site.hpp"
#include "height_mesh.hpp"
#include "roadway.hpp"
#include "space.hpp"
#include <array>
#include <cstring>
#include <stdexcept>

namespace fly {
namespace {
struct Header {
    char magic[8];
    uint32_t roofs, barriers;
};

struct Roof {
    float x, y, along, across, bearing, eave, rise, tone, door;
};

struct Barrier {
    float x, y, u, v, h;
};

static_assert(sizeof(Header) == 16 && sizeof(Roof) == 36 && sizeof(Barrier) == 20);

enum Finish {
    siding, roof, shutter, steel, chain, light, wall, shingle, door, pavement, concrete, signal,
    vessel, clerestory, guide
};

struct Surface {
    Finish part;
    double tone = 1., span = 0.;
};

struct Site {
    const HeightMesh &ground;
    std::vector<SiteVertex> mesh;

    double height(V3 p) const {
        double z = ground.height(p.x, p.y);
        if (!std::isfinite(z)) {
            throw std::runtime_error("Site lies outside the height survey");
        }
        return z;
    }

    void face(Surface s, V3 a, V3 b, V3 c, V3 d, double v0 = 0., double v1 = 0.,
              bool triangle = false, double u0 = 0., double apex = .5) {
        V3 n = unit(cross(b - a, c - a));
        auto byte = [](double x) { return uint32_t(std::lround(127 * x)) & 255; };
        uint32_t code = byte(n.x) | (byte(n.y) << 8) | (byte(n.z) << 16) | (uint32_t(s.part) << 24);
        double w = length(b - a);
        if (v0 == v1) {
            v1 = v0 + length(d - a);
        }
        auto point = [&](V3 p, double u, double v) {
            mesh.push_back({float(p.x), float(p.y), float(p.z), code, _Float16(u + u0), _Float16(v),
                            _Float16(s.tone), _Float16(s.span)});
        };
        point(a, 0, v0);
        point(b, w, v0);
        point(c, triangle ? w * apex : w, v1);
        if (!triangle) {
            point(c, w, v1);
            point(d, 0, v1);
            point(a, 0, v0);
        }
    }

    // Cut openings into the envelope instead of laying a shutter over a
    // continuous wall. Lintels and the jambs share the door's real depth
    // in the solar mesh and in views down the line of bays.
    void bays(V3 a, V3 b, V3 depth, Roof r) {
        V3 tangent = unit(b - a), inward = cross(zenith, tangent) * .098;
        double span = length(b - a), width = span * .83;
        double opening = std::min(r.eave * .89, 9.);
        double sill = height((a + b) * .5), top = std::min(a.z - .31, sill + opening);
        V3 lintel = zenith * (a.z - top), drop = depth - lintel;
        int count = std::clamp(int(std::lround(width / std::max(11.9, 3.8 * opening))), 1, 4);
        double pitch = width / count, margin = (span - width) * .5;
        Surface skin{siding, r.tone, span};
        V3 previous = a;
        for (int i = 0; i < count; ++i) {
            double x = margin + pitch * i + (i ? .115 : 0.);
            double y = margin + pitch * (i + 1) - (i + 1 < count ? .115 : 0.);
            V3 left = a + tangent * x, right = a + tangent * y;
            V3 p = left - lintel, q = right - lintel;
            V3 u = p + inward, v = q + inward;
            face(skin, previous - depth, left - depth, left, previous, -depth.z, 0,
                 false, dot(previous - a, tangent));
            face(skin, p, q, right, left, -lintel.z, 0, false, x);
            face({steel}, p - drop, u - drop, u, p);
            face({steel}, v - drop, q - drop, q, v);
            face({steel}, u, v, q, p);
            face({shutter, r.tone, y - x}, u - drop, v - drop, v, u, -drop.z, 0);
            previous = right;
        }
        face(skin, previous - depth, b - depth, b, previous, -depth.z, 0, false, span - margin);
        if (margin > 1.65 && opening > 3.1) {
            // Separate personnel access under a projecting rain hood.
            V3 p = a + tangent * (.5 * margin) - inward * .35;
            p.z = height(p) + 2.13;
            V3 u = tangent * .55, down = zenith * 2.37;
            face({door, r.tone, 1.1}, p - u - down, p + u - down, p + u, p - u, -down.z, 0);
            box({steel}, p - inward * 1.65 + zenith * .07, 1.35, .45, .087, tangent);
        }
    }

    // Extrude the footprint from a buried plinth to a level eave. Walk
    // all four edges, including intermediate terrain on long buildings.
    void building(Roof r) {
        if (!(std::abs(r.x) <= 4096 && std::abs(r.y) <= 4096 && r.along <= 220 &&
              r.along >= 3 && r.across >= 3 && r.across <= 220 && std::abs(r.bearing) <= 2 * pi &&
              r.eave > 1.5 && r.eave <= 30 && std::abs(r.rise) <= .32 * r.across &&
              r.tone >= 0 && r.tone <= 1 && r.door >= 0 && r.door <= 3 &&
              r.door == std::floor(r.door))) {
            throw std::runtime_error("Invalid roof footprint");
        }
        V3 centre{r.x, r.y}, axis{std::cos(r.bearing), std::sin(r.bearing)},
            normal = cross(zenith, axis);
        V3 u = axis * (.5 * r.along), v = normal * (.5 * r.across);
        auto outline = [&](V3 a, V3 b) {
            return std::array{centre - a - b, centre + a - b, centre + a + b, centre - a + b};
        };
        auto corner = outline(u, v);
        double base = height(centre), low = base, high = base;
        for (int i = 0; i < 4; i++) {
            V3 delta = corner[(i + 1) % 4] - corner[i];
            int segments = int(std::ceil(length(delta) * .5));
            for (int j = 0; j < segments; j++) {
                double z = height(corner[i] + delta * (double(j) / segments));
                low = std::min(low, z);
                high = std::max(high, z);
            }
        }
        double top = std::max(base + r.eave, high + 1.6);
        V3 depth = zenith * (top - low + .45);
        for (auto &p : corner) {
            p.z = top;
        }
        bool industrial = r.across > 14. || r.along > 26. || r.eave > 5.6;
        for (int i = 0; i < 4; ++i) {
            V3 a = corner[i], b = corner[(i + 1) % 4];
            if (industrial && i == int(r.door)) {
                bays(a, b, depth, r);
                continue;
            }
            V3 tangent = unit(b - a), out = cross(tangent, zenith);
            double w = length(b - a);
            bool highWindows = industrial && i == (int(r.door) + 2) % 4 && w >= 22 && r.eave > 4;
            Finish side = highWindows ? clerestory : industrial ? siding : wall;
            face({side, r.tone, w}, a - depth, b - depth, b, a, -depth.z, 0);
            if (i == int(r.door)) {
                V3 mid = (a + b) * .5 + out * .05;
                mid.z = std::min(top - .31, height(mid) + 2.06);
                V3 left = mid - tangent * .52, right = mid + tangent * .52;
                V3 bottom = zenith * (mid.z - low + .4);
                face({door, r.tone, 1.04}, left - bottom, right - bottom, right, left, -bottom.z, 0);
            }
        }
        // A positive rise specifies a central ridge, a negative rise a
        // single plane ascending toward +v. Two unequal spans can share
        // one crest with independent eave heights on either side.
        bool single = r.rise < 0;
        double rise = std::abs(r.rise);
        if (rise > 0.) {
            for (int i : {1, 3}) {
                V3 a = corner[i], b = corner[(i + 1) % 4];
                double apex = single ? (i == 1 ? 1. : 0.) : .5;
                V3 c = a + (b - a) * apex + zenith * rise;
                face({siding, r.tone}, a, b, c, c, 0, rise, true, 0, apex);
            }
            if (single) {
                V3 a = corner[2], b = corner[3], lift = zenith * rise;
                face({siding, r.tone}, a, b, b + lift, a + lift);
            }
        }
        // The overhang continues the slope past the wall. The upper
        // edge of a single plane terminates on the shared crest.
        double lip = industrial ? .16 : .26;
        V3 longSide = u + axis * lip;
        auto edge = outline(longSide, v + normal * lip);
        double slope = rise * (single ? 1. : 2.) / r.across;
        for (auto &p : edge) {
            p.z = top + .095 - lip * slope;
        }
        V3 ridge = centre + zenith * (top + .095 + rise);
        if (single)
            ridge = ridge + v;
        Surface skin{industrial || rise == 0 ? roof : shingle, r.tone};
        for (int i = 0; i < (single ? 2 : 4); i += 2) {
            V3 p = edge[i], q = edge[i + 1];
            V3 a = ridge + (i == 0 ? -longSide : longSide), b = ridge * 2 - a;
            skin.span = industrial && rise > 0 ? length(a - p) : 0.;
            face(skin, p, q, b, a);
            V3 trim = zenith * .17;
            face({steel}, p - trim, q - trim, q, p);
            face({steel}, q - trim, b - trim, b, q);
            face({steel}, a - trim, p - trim, p, a);
            if (single)
                face({steel}, b - trim, a - trim, a, b);
        }
    }

    void bridge(const RoadSpan &span) {
        V3 origin{span.x, span.y, span.z};
        V3 along{span.u, span.v, span.grade}, across{-span.v, span.u, -span.crossfall};
        double length = span.halfLength, width = span.halfWidth;
        // Every extrusion uses the same graded, cross-sloped deck.
        auto member = [&](Surface skin, Surface edge, double x, double y, double z, double a,
                          double b, double h) {
            V3 o = origin + along * x + across * y + zenith * z, u = along * a, v = across * b;
            std::array<V3, 4> top = {o - u - v, o + u - v, o + u + v, o - u + v};
            V3 down = zenith * h;
            face(skin, top[0], top[1], top[2], top[3]);
            face(edge, top[3] - down, top[2] - down, top[1] - down, top[0] - down);
            for (int i = 0; i < 4; i++) {
                V3 p = top[i], q = top[(i + 1) & 3];
                face(edge, p - down, q - down, q, p);
            }
        };
        Surface slab{concrete, .65}, curb{concrete, 1.}, rail{steel};
        member({pavement}, slab, 0, 0, 0, length, width, .33);
        int n = int(std::ceil(length / 1.35));
        for (int s : {-1, 1}) {
            double y = s * (width - .22);
            member(curb, slab, 0, y, .19, length, .21, .21);
            member(rail, rail, 0, y, .79, length, .086, .14);
            for (int i = 0; i < n; ++i) {
                double x = length * ((2 * i + 1.) / n - 1.);
                member(rail, rail, x, y, .68, .075, .067, .5);
            }
            member(slab, slab, s * (length - .48), 0, -.28, .47, width - .2, 4.4);
        }
        int beams = std::max(2, int(std::ceil(2 * width / 2.5)));
        for (int i = 0; i < beams; ++i) {
            double y = width * ((2 * i + 1.) / beams - 1.);
            member(slab, slab, 0, y, -.31, length - .35, .22, .71);
        }
    }

    // Both sides share UVs in metres. Preserve the same support interval
    // through every direction and grade change.
    void barrier(Barrier line) {
        V3 start{line.x, line.y}, end{line.u, line.v};
        double size = length(end - start);
        if (!(std::abs(start.x) <= 4096 && std::abs(start.y) <= 4096 && std::abs(end.x) <= 4096 &&
              std::abs(end.y) <= 4096 && size >= 1 && size <= 4096 && line.h >= .5 &&
              line.h <= 5)) {
            throw std::runtime_error("Invalid barrier");
        }
        int count = int(std::ceil(size / 2.8));
        V3 p = start;
        p.z = height(p);
        for (int i = 1; i <= count; ++i) {
            V3 q = start + (end - start) * (double(i) / count);
            q.z = height(q);
            V3 top = zenith * line.h, foot = zenith * .13;
            Surface fence{chain, line.h, length(q - p)};
            face(fence, p - foot, q - foot, q + top, p + top, -.13, line.h);
            face(fence, q - foot, p - foot, p + top, q + top, -.13, line.h);
            p = q;
        }
    }

    // The automatic straight-edge detector missed this bend along the
    // perimeter road. Lateral residuals of the 173 inlier returns are
    // under .26 m at p95. Stop at the last measured post.
    void perimeter() {
        constexpr V3 line[] = {
            {95.28, -124.21}, {113.67, -25}, {135.18, 90}, {152.47, 190},
            {161.26, 255},    {166.54, 318}, {167.56, 355}, {168.35, 418},
            {166.37, 494},    {162.81, 580}, {146.62, 900}, {129.78, 1248},
        };
        for (size_t i = 1; i < std::size(line); ++i) {
            V3 a = line[i - 1], b = line[i];
            barrier({float(a.x), float(a.y), float(b.x), float(b.y), 2.82f});
        }
    }

    void box(Surface s, V3 c, double width, double along, double high, V3 axis = east) {
        V3 x = axis * (width * .5), y = cross(zenith, axis) * (along * .5), z = zenith * high;
        V3 p[] = {c - x - y, c + x - y, c + x + y, c - x + y};
        for (int i = 0; i < 4; i++) {
            V3 a = p[i], b = p[(i + 1) % 4];
            face(s, a, b, b + z, a + z);
            if (s.part == guide) {
                s.span = 0.; // Only the front of the cabinet carries the legend.
            }
        }
        face(s, p[0] + z, p[1] + z, p[2] + z, p[3] + z);
        face(s, p[3], p[2], p[1], p[0]);
    }

    void rim(V3 origin, Surface material, double h, double lower, double upper) {
        V3 a = east;
        for (int side = 1; side <= 8; side++) {
            double t = side * pi / 4;
            V3 b{std::cos(t), std::sin(t)};
            V3 p = origin + zenith * h;
            face(material, origin + a * lower, origin + b * lower, p + b * upper, p + a * upper);
            a = b;
        }
    }

    // The localizer and shelter are smaller than the roof segmentation
    // threshold. The 3DEP returns separate eight antenna envelopes on a
    // level rail, a striped enclosure on a different bearing, and a pole.
    void localizer() {
        V3 base{62.30, -111.45};
        base.z = height(base);
        V3 axis{std::cos(rad(-4.88)), std::sin(rad(-4.88))}, side = cross(zenith, axis);
        box({concrete}, base - zenith * .34, 5.41, 3.93, .56, axis);
        V3 floor = base + zenith * .22;
        // A four-panel front and rear, with plain end caps.
        V3 a = axis * 2.62, b = side * 1.89, rise = zenith * 2.67;
        for (double s : {-1., 1.}) {
            V3 left = floor - (a + b) * s, right = floor + (a - b) * s;
            face({signal, 1., 5.24}, left, right, right + rise, left + rise);
            V3 end = right + b * (2 * s);
            face({signal}, right, end, end + rise, right + rise);
            for (double t : {-1., 1.}) {
                box({steel}, floor + a * s + b * t, .055, .055, rise.z, axis);
            }
        }
        box({steel}, floor + rise, 5.62, 4.21, .044, axis);
        box({siding, .75}, floor + rise + zenith * .044, 5.64, 4.28, .186, axis);
        box({steel}, floor + axis * 2.645, .06, 1.12, 2.17, axis);
        box({siding, .66}, floor + axis * 2.69, .04, 1.01, 2.12, axis);
        V3 vent = floor - axis * 2.683 - side * .69 + zenith * 1.63;
        box({steel}, vent, .09, .66, .45, axis);
        for (int j = 0; j < 5; ++j) {
            box({siding, .54}, vent + zenith * (.07 + j * .08), .16, .69, .038, axis);
        }
        V3 cabinet = floor + axis * 3.32;
        box({concrete}, cabinet - zenith * .46, .92, .86, .32, axis);
        box({steel}, cabinet - zenith * .14, .72, .66, .90, axis);

        V3 p{.52, -97.70};
        p.z = height(p) + 1.88;
        box({siding, .68}, p - north * .83 - zenith * 1.41, 15.58, .12, .23);
        for (int i = 0; i < 8; ++i) {
            double x = 1.965 * (i - 3.5);
            V3 centre = p + east * x;
            for (double y : {-.83, .83}) {
                V3 foot = centre + north * y;
                foot.z = height(foot) - .18;
                box({concrete}, foot, .54, .52, .31);
                box({signal, 0.}, foot + zenith * .13, .09, .085, p.z - foot.z - .13);
            }
            box({signal, .25}, centre, 1.32, 3.12, .123);
            box({signal}, centre + zenith * .123, .16, 3.13, .066);
        }
        V3 pole{66.58, -124.78};
        pole.z = height(pole);
        rim(pole - zenith * .15, {steel}, 6.95, .115, .072);
        box({steel}, pole + zenith * 2.68, 1.02, .76, 1.29);
        box({siding, .78}, pole + zenith * 3.97, 1.17, .87, .08);
    }

    // Follow the measured droop from mouth to tip. Both sides of the
    // open fabric tube remain visible when flying past the mast.
    void windCone() {
        V3 p{-213.24, 435.74};
        p.z = height(p);
        box({concrete}, p - zenith * .16, .86, .86, .31);
        rim(p, {steel}, 6.51, .119, .056);
        box({light, .9}, p + zenith * 6.51, .16, .16, .12);
        V3 along = unit(V3{-2.19, -1.87}), across = cross(zenith, along);
        for (double z : {5.21, 6.11}) {
            box({steel}, p + along * .09 + zenith * (z - .02), .24, .056, .04, along);
        }
        auto point = [&](double t, double phi) {
            V3 radial = across * std::cos(phi) + zenith * std::sin(phi);
            return p + along * (t * 3.10 + .16) + zenith * (5.66 - t * t * 1.42) +
                   radial * (.45 - .265 * t);
        };
        for (int i = 0; i < 3; ++i) {
            double t = i / 3., u = (i + 1.) / 3.;
            for (int j = 0; j < 10; ++j) {
                double a = j * pi / 5., b = (j + 1.) * pi / 5.;
                V3 e = point(t, a), f = point(t, b), g = point(u, b), h = point(u, a);
                face({signal, .5}, e, f, g, h);
                face({signal, .5}, f, e, h, g);
            }
        }
    }

    // Shop-welded plate courses with a shallow conical head. Keep the
    // actual face normals for solar projection. The local coordinate
    // across each chord recovers the round shell normal for lighting.
    void tank(V3 base, double diameter, double h, double tone) {
        base.z = height(base);
        constexpr int sides = 16;
        double r = .5 * diameter, chord = r * std::sin(pi / sides);
        Surface shell{vessel, tone, r * std::cos(pi / sides)};
        V3 top = base + zenith * h, crown = top + zenith * (.07 * r);
        V3 depth = zenith * (h + .28);
        V3 a = top + east * r;
        for (int i = 1; i <= sides; ++i) {
            double t = 2 * pi * i / sides;
            V3 b = top + V3{std::cos(t), std::sin(t)} * r;
            face(shell, a - depth, b - depth, b, a, -.28, h, false, -chord);
            face({vessel, tone}, a, b, crown, crown, 0, r, true);
            a = b;
        }
        // Low cleanout flange, cover and plate on the service side.
        V3 service = base - north * r;
        box({steel}, service - zenith * .09, .86, .16, 1.15);
        box({vessel, tone}, service - north * .10 - zenith * .08, .81, .085, 1.11);
        box({steel}, service + zenith * 1.31, .29, .046, .14);
    }

    void yard() {
        // Two stacks ahead of the fabrication hall. The stock moves.
        // The tall bank, lower front rank and gap between them use
        // multi-view triangulation and the yard's API 12F sizes.
        tank({224.80, 756.70}, 3.66, 6.10, .96);
        tank({230.63, 759.32}, 3.66, 6.10, .94);
        tank({231.45, 753.06}, 3.66, 6.10, .86);
        tank({236.41, 757.29}, 3.66, 6.10, .88);
        tank({237.94, 752.83}, 3.66, 6.10, .72);
        tank({241.46, 803.89}, 3.66, 7.62, .32);
        for (int i = 0; i < 5; ++i) {
            tank({247.50, 802.0 - i * 4.65}, 3.66, 7.62, .30);
            tank({253.10, 802.0 - i * 4.65}, 3.66, 7.62, .35);
        }

        // These seven circular plate tops were split into twelve trees
        // by the crown extraction. The median returns above ground are
        // 7.40 and 4.95 m, including the slight pitch of the heads.
        for (V3 p : {V3{312.01, 820.50}, V3{316.71, 824.26}}) {
            tank(p, 4.72, 7.32, .22);
        }
        for (V3 p : {V3{330.68, 794.19}, V3{335.28, 798.18}, V3{339.74, 802.16},
                     V3{318.70, 836.89}, V3{323.32, 840.21}}) {
            tank(p, 4.72, 4.88, .68);
        }
    }

    void entrance() {
        // The small return clusters either side of the chamfer occur at
        // a 7.6 m pitch. Only the two crossarms rise above grade between
        // the piers, so the survey doesn't support a continuous wall.
        auto pier = [&](V3 p, double h, V3 axis) {
            p.z = height(p);
            box({concrete, .79, .205}, p - zenith * .12, .62, .62, h, axis);
            box({concrete, 1., .205}, p + zenith * (h - .12), .76, .76, .12, axis);
        };
        V3 along = unit(V3{.366, -7.598});
        for (int i = 0; i <= 16; ++i) {
            pier({199.064 + i * .366, 522.162 - i * 7.598}, 1.59, along);
        }
        pier({209.16, 396.76}, 1.62, unit(V3{4., -3.72}));
        V3 across = unit(V3{7.581, .325});
        for (int i = 0; i < 10; ++i) {
            pier({213.224 + i * 7.581, 392.615 + i * .325}, 1.68, across);
        }
        for (double x : {289.10, 292.48, 295.74, 299.01}) {
            pier({x, 395.69 + (x - 289.10) * .043}, 1.68, across);
        }

        // The pale upright on the verge was located by relative parallax
        // against the two trees inside the bend. Its hardware is inferred.
        V3 pad{204.72, 395.75};
        pad.z = height(pad);
        box({concrete}, pad - zenith * .11, 1.02, .94, .36);
        V3 base = pad + zenith * .25;
        box({vessel, .94}, base, .58, .82, 1.73);
        box({steel}, base - east * .30 + zenith * .05, .02, .76, 1.48);
        box({vessel, 1.}, base - east * .32 + zenith * .075, .02, .71, 1.43);
        box({steel}, base - east * .34 + north * .27 + zenith * .8, .03, .04, .16);
        box({vessel, .81}, base + zenith * 1.73, .71, .89, .052);
    }

    void poles() {
        // Isolated transverse support clusters at the roadside and
        // beside the service entries. The sparse scan resolves no spans.
        auto support = [&](V3 p, double h, double angle) {
            p.z = height(p);
            V3 axis{std::cos(angle), std::sin(angle)};
            rim(p - zenith * .14, {steel}, h + .14, .164, .095);
            V3 q = p + zenith * (h - .36);
            box({steel}, q, 2.26, .12, .14, axis);
            for (double offset : {-.93, .93}) {
                box({siding, .58}, q + axis * offset + zenith * .14, .125, .125, .22, axis);
            }
        };
        support({193.54, 226.84}, 7.49, .08);
        support({198.65, 252.93}, 8.45, .05);
        support({221.12, 258.04}, 8.39, 2.15);
        support({200.65, 290.87}, 7.81, .16);
        support({202.66, 306.22}, 8.12, .07);
        support({206.21, 359.53}, 8.16, -.09);
        support({204.10, 410.24}, 8.21, .03);
        support({200.12, 485.57}, 8.82, -.07);
        support({196.80, 548.83}, 7.93, .06);
        support({184.15, 793.70}, 9.72, 1.86);
        support({203.86, 799.70}, 10.46, 2.33);
        support({213.35, 824.30}, 9.91, 2.55);
        support({182.02, 846.10}, 9.45, .05);
        support({264.30, 870.45}, 10.20, 2.37);
    }

    // At the two western connectors the sparse survey catches the
    // cabinets as well as exposed concrete beside the uprights.
    void signs() {
        auto board = [&](V3 p, bool hold, bool alpha) {
            p.z = height(p);
            V3 axis = hold ? -north : -east;
            double width = hold ? 2.134 : .8382;
            double sill = hold ? .16 : alpha ? .24 : .13;
            box({concrete}, p - zenith * .17, width + 1.10, 1.22, .225, axis);
            for (double offset : {-.36, .36}) {
                V3 post = p + axis * (offset * width);
                rim(post + zenith * .055, {steel}, .031, .092, .074);
                rim(post + zenith * .086, {steel}, sill - .086, .034, .034);
            }
            box({guide, double(alpha), width}, p + zenith * sill, width, .225, .4572, axis);
            box({signal}, p + zenith * (sill + .4572), width + .034, .255, .047, axis);
        };
        board({-21.19, 39.76}, false, true);
        board({-75.97, 21.43}, true, true);
        board({-21.45, 251.1}, false, false);
        board({-76.0, 236.2}, true, false);
    }

    void lighting() {
        for (double x : {-17.4, 17.4}) {
            for (int i = 0; i < 30; ++i) {
                V3 p{x, 30. + 60 * i};
                p.z = height(p);
                rim(p - zenith * .04, {steel}, .11, .115, .074);
                rim(p + zenith * .07, {light, 0}, .20, .029, .026);
                rim(p + zenith * .27, {light, 0}, .065, .038, .06);
                rim(p + zenith * .335, {light, 1}, .09, .055, .009);
            }
        }
        // The wing bar crosses a shallow grade. Seat the columns on the
        // local ground, keeping the four lens centres on one level line.
        // Four 3DEP returns and the four NAIP pads agree to 0.6 m.
        // Tops are 0.45 m above the local runway centreline.
        constexpr double station = 435.1;
        double lens = height({0., station}) + .28;
        for (int i = 0; i < 4; ++i) {
            V3 p{-30.4 - i * 9.144, station, lens};
            for (double x : {-.39, .39}) {
                V3 post = p + east * x;
                post.z = height(post) - .16;
                box({steel}, post, .062, .062, lens - post.z - .16);
            }
            box({siding, .95}, p - zenith * .17, 1.15, .62, .34);
            box({steel}, p - zenith * .132 - north * .32, 1.08, .03, .264);
            // From the runway outwards, +30', +10', -10' and -30'.
            double slope = std::tan(rad(3.5 - i / 3.));
            for (double x : {-.28, .28}) {
                V3 centre = p + east * x - north * .34;
                V3 dx = east * .105, dz = zenith * .095;
                face({light, .5, slope}, centre - dx - dz, centre + dx - dz,
                     centre + dx + dz, centre - dx + dz);
            }
        }
    }
};
} // namespace

SiteGeometry buildSite(const HeightMesh &ground, std::span<const uint8_t> data,
                       std::span<const RoadSpan> decks) {
    auto take = [&]<class T>(T &record) {
        if (data.size() < sizeof(T)) {
            throw std::runtime_error("Truncated site");
        }
        std::memcpy(&record, data.data(), sizeof(T));
        data = data.subspan(sizeof(T));
    };
    Header header;
    take(header);
    if (std::memcmp(header.magic, "EFSITE02", 8) || header.roofs > 4096 || header.barriers > 2048 ||
        data.size() != header.roofs * sizeof(Roof) + header.barriers * sizeof(Barrier)) {
        throw std::runtime_error("Invalid site header");
    }
    Site site{ground, {}};
    site.mesh.reserve(header.roofs * 92 + header.barriers * 512 + 28000);
    for (uint32_t i = 0; i < header.roofs; ++i) {
        Roof r;
        take(r);
        site.building(r);
    }
    for (const auto &deck : decks) {
        site.bridge(deck);
    }
    site.lighting();
    site.signs();
    site.localizer();
    site.windCone();
    site.yard();
    site.entrance();
    site.poles();
    uint32_t firstThin = site.mesh.size();
    site.perimeter();
    for (uint32_t i = 0; i < header.barriers; ++i) {
        Barrier f;
        take(f);
        site.barrier(f);
        if (site.mesh.size() > 1000000) {
            throw std::runtime_error("Excessive barrier length");
        }
    }
    return {std::move(site.mesh), firstThin};
}
} // namespace fly
