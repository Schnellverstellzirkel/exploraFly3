#include "fold.hpp"
#include "foil.hpp"
#include "sweep.hpp"

namespace fly::wyvern {
namespace {
// Position along the fold, measured in fractions of the local chord.
constexpr double station = 2.65, front = .12, main = .35;

enum Enamel {
    sky = 0,
    deck = 1,
    graphite = 2,
    steelOxide = 3,
    alloy = 4,
    red = 6,
    ochre = 7,
    seal = 8
};

double height(const Section &s, double t, double face) {
    double camber = 4 * s.camber * t * (1 - t) + (.3 - t) * std::tan(s.incidence);
    return s.level + s.chord() * (camber + face * halfThickness(t, s.thickness));
}

double surface(double x, double y, double face) {
    auto s = wingSection(x);
    return height(s, (s.leading - y) / s.chord(), face);
}

struct Contact {
    V3 p, n;
};

// Tangents of the curved wing, independent of the triangulation of a flange.
Contact contact(double x, double y, double face, double lift) {
    constexpr double h = .00025;
    auto s = wingSection(x);
    auto z = [&](double ordinate) { return height(s, (s.leading - ordinate) / s.chord(), face); };
    double dx = surface(x - h, y, face) - surface(x + h, y, face);
    double dy = z(y - h) - z(y + h);
    return {{x, y, z(y) + face * lift}, unit({dx, dy, 2 * h}) * face};
}

struct Fittings {
    Builder &b;

    uint32_t vertex(Enamel finish, V3 p, V3 n, float ao = 1) {
        uint32_t i = b.vertices.size();
        b.vertices.push_back({pack(p, paint), pack(n, ao), {0, 0, 0, float(finish)}});
        return i;
    }

    void triangle(uint32_t a, uint32_t d, uint32_t c, bool flip = false) {
        if (flip) {
            std::swap(d, c);
        }
        b.indices.push_back(a);
        b.indices.push_back(d);
        b.indices.push_back(c);
    }

    // One closed strip with no duplicate seam vertex.
    void band(uint32_t a, uint32_t c, uint32_t count, bool flip = false) {
        for (uint32_t i = 0, j = count - 1; i < count; j = i++) {
            triangle(a + j, a + i, c + i, flip);
            triangle(a + j, c + i, c + j, flip);
        }
    }

    void cap(uint32_t centre, uint32_t ring, uint32_t count, bool flip = false) {
        for (uint32_t i = 0, j = count - 1; i < count; j = i++) {
            triangle(centre, ring + j, ring + i, flip);
        }
    }

    // Pressed plate with clipped corners. The bevel shares the analytic skin
    // normal at its crown, so the highlight stays flat across the broad face.
    void plate(Enamel finish, double x, double y, double face, double rx, double ry, double z,
               double skirt = -.003, double bevel = .0018) {
        double cut = std::min(.012, .36 * std::min(rx, ry));
        std::array<V3, 8> rim{{{rx, ry - cut},
                               {rx - cut, ry},
                               {cut - rx, ry},
                               {-rx, ry - cut},
                               {-rx, cut - ry},
                               {cut - rx, -ry},
                               {rx - cut, -ry},
                               {rx, cut - ry}}};
        auto centre = contact(x, y, face, z);
        uint32_t hub = vertex(finish, centre.p, centre.n);
        for (V3 r : rim) {
            auto a = contact(x + r.x, y + r.y, face, z);
            vertex(finish, a.p, a.n);
        }
        for (V3 r : rim) {
            constexpr double corner = .414213562373095;
            auto outward = unit(V3{std::copysign(std::abs(r.x) == rx ? 1. : corner, r.x),
                                   std::copysign(std::abs(r.y) == ry ? 1. : corner, r.y), 0});
            double sx = x + r.x + std::copysign(bevel, r.x);
            double sy = y + r.y + std::copysign(bevel, r.y);
            vertex(finish, {sx, sy, surface(sx, sy, face) + face * skirt}, outward, .52f);
        }
        cap(hub, hub + 1, 8, face < 0);
        band(hub + 1, hub + 9, 8, face > 0);
    }

    template <int N = 8> static std::array<V3, N> circle(V3 n) {
        static_assert(N == 6 || N == 8 || N == 12 || N == 24);
        V3 x = unit(cross(n, east)), y = cross(n, x);
        if constexpr (N == 24) {
            auto half = circle<12>(n);
            std::array<V3, 24> out;
            for (unsigned i = 0; i < 12; ++i) {
                out[2 * i] = half[i];
                out[2 * i + 1] = unit(half[i] + half[(i + 1) % 12]);
            }
            return out;
        } else if constexpr (N == 8) {
            constexpr double u = .7071067811865475;
            return {x, u * (x + y), y, u * (y - x), -x, -u * (x + y), -y, u * (x - y)};
        } else {
            constexpr double c = .8660254037844386;
            V3 a = .5 * x + c * y, b = -.5 * x + c * y;
            if constexpr (N == 6) {
                return {x, a, b, -x, -a, -b};
            } else {
                V3 d = c * x + .5 * y, e = -c * x + .5 * y;
                return {x, d, a, y, b, e, -x, -d, -a, -y, -b, -e};
            }
        }
    }

    // Rounded caps and pin collars. The angular samples have no
    // trigonometric cost and the inner disc needs no centre poles.
    template <int N = 8>
    void button(Enamel finish, V3 p, V3 n, double r, double rise, float ao = 1) {
        auto rays = circle<N>(n);
        uint32_t start = b.vertices.size();
        for (V3 d : rays) {
            vertex(finish, p + r * d, d, .62f * ao);
        }
        for (V3 d : rays) {
            vertex(finish, p + .85 * r * d + rise * n, n, ao);
        }
        band(start, start + N, N);
        for (uint32_t i = 1; i < N - 1; ++i) {
            triangle(start + N, start + N + i, start + N + 1 + i);
        }
    }

    void fastener(double x, double y, double face, double z) {
        auto [p, n] = contact(x, y, face, z);
        uint32_t hub = vertex(steelOxide, p + n * .0018, n);
        for (V3 r : circle<6>(n)) {
            vertex(steelOxide, p + r * .0076 - n * .00065, unit(n + r * .68), .83f);
        }
        cap(hub, hub + 1, 6);
    }

    // Folded retaining wire over the aft end of each pivot. Both wire ends
    // terminate in the shoulder. Four radial samples share a smooth normal.
    void retainer(V3 p, V3 n, double r) {
        V3 up = cross(n, east);
        constexpr V3 shape[]{{-.38, .0046, .115}, {-.65, .0069, .13},   {-.78, .0078, .04},
                             {-.77, .0079, -.08}, {-.64, .0079, -.145}, {-.43, .0079, -.02},
                             {.47, .0079, .015},  {.62, .0064, -.14},   {.409, .0034, -.185}};
        auto point = [=](size_t i) {
            V3 q = shape[i];
            return p + east * (q.x * r) + n * q.y + up * (q.z * r);
        };
        for (size_t i = 0; i < std::size(shape); ++i) {
            V3 a = point(i);
            V3 t = unit(unit(a - point(i ? i - 1 : 0), {}) +
                        unit(point(std::min(i + 1, std::size(shape) - 1)) - a, {}));
            V3 side = unit(cross(t, n)), frontFace = cross(side, t);
            uint32_t edge = b.vertices.size();
            for (V3 d : {frontFace, side, -frontFace, -side}) {
                vertex(steelOxide, a + .00115 * d, d);
            }
            if (i) {
                band(edge - 4, edge, 4);
            }
        }
    }

    // Cross section of a lug. The upper arc is concentric with the pin,
    // the forged web runs out into the plate and sinks through the skin.
    void lug(V3 pin, V3 axis, double side, double r, double a, double end) {
        constexpr double u = .8660254037844386;
        constexpr V3 section[]{{-.5, 0, -u},    {-u, 0, -.5},    {-1, 0, 0}, {-u, 0, .5},
                               {-.5, 0, u},     {0, 0, 1},       {.5, 0, u}, {1.8, 0, .116},
                               {2.36, 0, -.48}, {2.42, 0, -1.69}};
        constexpr uint32_t size = std::size(section);
        V3 lateral = side * east, vertical = cross(east, axis);
        uint32_t base = b.vertices.size();
        for (double t : {a, end}) {
            V3 centre = pin + t * axis, normal = t == a ? -axis : axis;
            for (V3 q : section) {
                vertex(deck, centre + .92 * r * (lateral * q.x + vertical * q.z), normal, .82f);
            }
            for (uint32_t i = 0; i < size; ++i) {
                V3 q = section[i];
                V3 n = i <= 6 ? lateral * q.x + vertical * q.z
                              : unit(lateral + vertical * (i == 7   ? 1.24
                                                           : i == 8 ? .45
                                                                    : .04));
                vertex(deck, centre - normal * .0015 + r * (lateral * q.x + vertical * q.z), n,
                       i == 0 || i == size - 1 ? .57f : 1.f);
            }
        }
        bool flip = side < 0;
        band(base, base + size, size, flip);
        band(base + size, base + 3 * size, size, flip);
        band(base + 3 * size, base + 2 * size, size, flip);
        for (uint32_t i = 1; i < size - 1; ++i) {
            triangle(base, base + i, base + i + 1, !flip);
            triangle(base + 2 * size, base + 2 * size + i, base + 2 * size + i + 1, flip);
        }
    }

    void hinge(V3 hub, V3 axis, double radius) {
        // An inboard fork straddles the outboard tongue. The gap reveals
        // the pivot shaft, with a shouldered head and retaining nut.
        double half = 2.47 * radius;
        for (double side : {-1., 1.}) {
            double x = station + side * .05;
            plate(deck, x, hub.y, 1, .043, half + .015, .0042);
            for (double end : {-1., 1.}) {
                fastener(x + side * .025, hub.y + end * half * .80, 1, .0042);
            }
            fastener(x + side * .022, hub.y, 1, .0042);
        }
        lug(hub, axis, -1, radius, -half, -.52 * half);
        lug(hub, axis, 1, radius, -.46 * half, .46 * half);
        lug(hub, axis, -1, radius, .52 * half, half);
        uint32_t start = b.vertices.size();
        auto rays = circle(axis);
        for (double t : {-half, half}) {
            for (V3 n : rays) {
                vertex(steelOxide, hub + axis * t + n * (radius * .46), n, .64f);
            }
        }
        band(start, start + 8, 8);
        for (V3 end : {-axis, axis}) {
            V3 p = hub + end * (half - .0002);
            button<12>(steelOxide, p, end, .76 * radius, .0031);
            button<6>(alloy, p + end * .0026, end, .62 * radius, .0045);
        }
        retainer(hub - axis * (half - .0002), -axis, radius);
    }

    void lock(double y) {
        // Keep the interlocking lower spar fittings low against the belly.
        for (double side : {-1., 1.}) {
            double x = station + side * .05;
            plate(sky, x, y, -1, .042, .062, .0044);
            for (double a : {-.039, .039}) {
                fastener(x + side * .019, y + a, -1, .0044);
            }
        }
        plate(steelOxide, station, y, -1, .046, .017, .0078, .002);
        auto [p, n] = contact(station + .027, y, -1, .0073);
        button(alloy, p, n, .012, .003);
        button<6>(graphite, p + n * .0028, n, .005, .00065, .41f);
    }

    void jack(double y) {
        // The hydraulic ram is internal. Only its sealed inspection cover,
        // the pivot end and the closed, captive latch remain exposed.
        // Centre on the inboard access bay, just aft of its removable lid.
        // Keep the entire cover clear of the service lettering.
        double x = station - .407;
        plate(seal, x, y, 1, .133, .058, .0028);
        plate(deck, x, y, 1, .128, .053, .0049, .002);
        for (double side : {-1., 1.}) {
            fastener(x + side * .105, y + .032, 1, .0049);
            fastener(x + side * .105, y - .032, 1, .0049);
        }
        auto [p, n] = contact(x + .079, y, 1, .004);
        button(steelOxide, p, n, .028, .0046);
        button(deck, p + n * .0041, n, .019, .0023);
        plate(steelOxide, x - .018, y, 1, .054, .014, .0069, .004, .001);
        plate(alloy, x - .014, y, 1, .043, .008, .0084, .006, .001);
    }

    // The fictional sweep bearing sits between the two historical fold pins.
    // The boot follows the curved skin. Its seat and race are horizontal so
    // the outer lip retains the rotating cap throughout its 15 degree travel.
    void sweepDrive() {
        static_assert(station == sweepPivotX);
        constexpr double y = sweepPivotY;
        V3 seat{station, y, surface(station, y, 1)};
        auto rays = circle<24>(zenith);
        uint32_t first = b.vertices.size();
        for (V3 d : rays) {
            V3 q = seat + .092 * d;
            q.z = surface(q.x, q.y, 1);
            seat.z = std::max(q.z, seat.z);
            vertex(deck, q - .003 * zenith, d, .52f);
        }
        seat.z += .0045;
        auto ring = [&](Enamel finish, double r, double h, double slope, float ao = 1) {
            for (V3 d : rays) {
                vertex(finish, seat + r * d + h * zenith, unit(zenith + slope * d), ao);
            }
        };
        ring(deck, .085, 0, .32);
        ring(deck, .067, 0, 0);
        band(first, first + 24, 24);
        band(first + 24, first + 48, 24);

        // Dark double-lip seal. The cap overlaps the seal even halfway
        // between two radial samples where polygonal support is lowest.
        first = b.vertices.size();
        ring(seal, .071, -.001, .8, .42f);
        ring(seal, .068, .0017, .12, .8f);
        ring(seal, .062, .0001, 0, .4f);
        ring(seal, .046, .0017, -.12, .8f);
        for (unsigned j = 0; j < 3; ++j) {
            band(first + 24 * j, first + 24 * (j + 1), 24);
        }

        // Fixed stop shoulders sit just outside the path of the key.
        for (double a : {rad(8.), rad(-23.)}) {
            V3 d{std::cos(a), std::sin(a), 0};
            button<6>(steelOxide, seat + .076 * d - .001 * zenith, zenith, .0047, .0085);
        }
        for (int i : {1, 8, 12, 15, 23}) {
            V3 p = seat + .076 * rays[i];
            uint32_t hub = vertex(steelOxide, p + .0013 * zenith, zenith);
            for (V3 d : circle<6>(zenith)) {
                vertex(steelOxide, p + .004 * d - .0004 * zenith, unit(zenith + .7 * d), .78f);
            }
            cap(hub, hub + 1, 6);
        }

        // A flush stationary access plug closes the opposite face.
        V3 lower{station, y, surface(station, y, -1)};
        button<12>(seal, lower + .004 * zenith, -zenith, .063, .009);
        button<12>(sky, lower - .0043 * zenith, -zenith, .055, .0026);
        button<6>(steelOxide, lower - .0062 * zenith, -zenith, .013, .0034);

        // The cap, key and central fastener form one rigid unit (part 19).
        first = b.vertices.size();
        button<24>(steelOxide, seat - .0013 * zenith, zenith, .057, .006);
        button<6>(alloy, seat + .0037 * zenith, zenith, .019, .0047);
        constexpr V3 outline[] = {
            {.012, -.004}, {.073, -.004}, {.079, 0}, {.073, .004}, {.012, .004}};
        constexpr unsigned m = std::size(outline);
        uint32_t key = b.vertices.size();
        for (unsigned i = 0; i < m; ++i) {
            V3 edge = outline[(i + 1) % m] - outline[(i + m - 1) % m];
            vertex(ochre, seat + outline[i] + .0032 * zenith,
                   unit(unit(cross(edge, zenith)) - .45 * zenith));
        }
        for (V3 q : outline) {
            vertex(ochre, seat + q + .0064 * zenith, zenith);
        }
        band(key, key + m, m);
        for (unsigned i = 1; i < m - 1; ++i) {
            triangle(key + m, key + m + i, key + m + i + 1);
            triangle(key, key + i + 1, key + i);
        }
        for (size_t i = first; i < b.vertices.size(); ++i) {
            b.vertices[i].param.z = 19;
        }
    }

    void indicator(double y) {
        // The unlit lens retracts into the bezel. Its edge enters the
        // sloping throat below the lip so the aperture occludes it at grazing angles.
        // Seat the warning bezel between the walkway and the fold doubler.
        auto [p, n] = contact(station - .126, y, 1, 0);
        auto rays = circle(n);
        uint32_t first = b.vertices.size();
        for (V3 d : rays) {
            vertex(steelOxide, p - n * .003 + d * .024, d, .62f);
        }
        for (V3 d : rays) {
            vertex(steelOxide, p + n * .0048 + d * .021, n);
        }
        for (V3 d : rays) {
            vertex(steelOxide, p + n * .0048 + d * .014, unit(n - d * .56), .79f);
        }
        for (V3 d : rays) {
            vertex(steelOxide, p + d * .009, -d, .21f);
        }
        for (uint32_t j = first; j < first + 24; j += 8) {
            band(j, j + 8, 8);
        }
        uint32_t hub = vertex(red, p + n * .002, n, .28f);
        for (V3 d : rays) {
            vertex(red, p + n * .00125 + d * .01175, unit(n + d * .14), .14f);
        }
        cap(hub, hub + 1, 8);
    }
};
} // namespace

void fold(Builder &b) {
    Fittings f{b};
    auto s = wingSection(station);
    auto point = [&](double t) { return V3{station, s.leading - t * s.chord(), height(s, t, 1)}; };
    V3 fore = point(front), aft = point(main);
    // Offset a single straight secant by the maximum sag of the upper skin.
    // Using independent local tangent frames here would skew the pivots.
    double rise = 0;
    for (int i = 1; i < 16; ++i) {
        double u = i / 16.;
        rise = std::max(rise, point(std::lerp(front, main, u)).z - std::lerp(fore.z, aft.z, u));
    }
    V3 axis = unit(fore - aft), offset = zenith * (rise + .005);
    size_t v0 = b.vertices.size(), i0 = b.indices.size();
    f.hinge(fore + offset, axis, .021);
    f.hinge(aft + offset, axis, .025);
    f.lock(fore.y);
    f.lock(aft.y);
    f.jack(aft.y - .211);
    f.indicator(point(.212).y);
    f.sweepDrive();

    // Share construction work. Reverse winding with the reflection.
    size_t count = b.vertices.size() - v0, stop = b.indices.size();
    for (size_t i = v0; i < v0 + count; ++i) {
        Vertex v = b.vertices[i];
        v.point.x = -v.point.x;
        v.normal.x = -v.normal.x;
        b.vertices.push_back(v);
    }
    for (size_t i = i0; i < stop; i += 3) {
        f.triangle(b.indices[i] + count, b.indices[i + 1] + count, b.indices[i + 2] + count, true);
    }
    // A.P. 4272C-P.N., pp. 22–23. The third, master light is starboard only.
    f.indicator(point(.244).y);
}
} // namespace fly::wyvern
