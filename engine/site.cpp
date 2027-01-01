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

enum Finish { siding, roof, shutter, steel, chain, light, wall, shingle, door, pavement, concrete };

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
              bool triangle = false) {
        V3 n = unit(cross(b - a, c - a));
        auto byte = [](double x) { return uint32_t(std::lround(127 * x)) & 255; };
        uint32_t code = byte(n.x) | (byte(n.y) << 8) | (byte(n.z) << 16) | (uint32_t(s.part) << 24);
        double w = length(b - a);
        if (v0 == v1) {
            v1 = v0 + length(d - a);
        }
        auto point = [&](V3 p, double u, double v) {
            mesh.push_back({float(p.x), float(p.y), float(p.z), code, _Float16(u), _Float16(v),
                            _Float16(s.tone), _Float16(s.span)});
        };
        point(a, 0, v0);
        point(b, w, v0);
        point(c, triangle ? w * .5 : w, v1);
        if (!triangle) {
            point(c, w, v1);
            point(d, 0, v1);
            point(a, 0, v0);
        }
    }

    // Extrude the footprint from a buried plinth to a level eave. Walk
    // all four edges, including intermediate terrain on long buildings.
    void building(Roof r) {
        if (!(std::abs(r.x) <= 4096 && std::abs(r.y) <= 4096 && r.along <= 220 &&
              r.along >= r.across && r.across >= 3 && std::abs(r.bearing) <= 2 * pi &&
              r.eave > 1.5 && r.eave <= 30 && r.rise >= 0 && r.rise <= .32 * r.across &&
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
            V3 tangent = unit(b - a), out = cross(tangent, zenith);
            double w = length(b - a);
            face({industrial ? siding : wall, r.tone, w}, a - depth, b - depth, b, a, -depth.z, 0);
            if (i == int(r.door)) {
                double width = industrial ? w * .83 : 1.04;
                double h = industrial ? std::min(r.eave * .89, 9.) : 2.06;
                V3 mid = (a + b) * .5 + out * .05;
                mid.z = std::min(top - .31, height(mid) + h);
                V3 left = mid - tangent * (.5 * width), right = mid + tangent * (.5 * width);
                V3 bottom = zenith * (mid.z - low + .4);
                face({industrial ? shutter : door, r.tone, width}, left - bottom, right - bottom,
                     right, left, -bottom.z, 0);
            }
        }
        if (r.rise > 0) {
            for (int i : {1, 3}) {
                V3 a = corner[i], b = corner[(i + 1) % 4], c = (a + b) * .5 + zenith * r.rise;
                face({siding, r.tone}, a, b, c, c, 0, r.rise, true);
            }
        }
        // Each roof slopes along its second axis. The overhang continues
        // the slope past the wall instead of steepening the ridge.
        double lip = industrial ? .16 : .26;
        V3 longSide = u + axis * lip;
        auto edge = outline(longSide, v + normal * lip);
        for (auto &p : edge) {
            p.z = top + .095 - lip * r.rise * 2 / r.across;
        }
        V3 ridge = centre + zenith * (top + .095 + r.rise);
        Surface skin{industrial || r.rise == 0 ? roof : shingle, r.tone};
        for (int i : {0, 2}) {
            V3 p = edge[i], q = edge[i + 1];
            V3 a = ridge + (i == 0 ? -longSide : longSide), b = ridge * 2 - a;
            face(skin, p, q, b, a);
            V3 trim = zenith * .17;
            face({steel}, p - trim, q - trim, q, p);
            face({steel}, q - trim, b - trim, b, q);
            face({steel}, a - trim, p - trim, p, a);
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

    void box(Surface s, V3 c, double width, double along, double high) {
        V3 x = east * (width * .5), y = north * (along * .5), z = zenith * high;
        V3 p[] = {c - x - y, c + x - y, c + x + y, c - x + y};
        for (int i = 0; i < 4; i++) {
            V3 a = p[i], b = p[(i + 1) % 4];
            face(s, a, b, b + z, a + z);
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
    site.mesh.reserve(header.roofs * 92 + header.barriers * 512 + 12600);
    for (uint32_t i = 0; i < header.roofs; ++i) {
        Roof r;
        take(r);
        site.building(r);
    }
    for (const auto &deck : decks) {
        site.bridge(deck);
    }
    site.lighting();
    uint32_t firstThin = site.mesh.size();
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
