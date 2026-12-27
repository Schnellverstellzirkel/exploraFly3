#include "ground_flora.hpp"
#include "branches_private.hpp"
#include <bit>
#include <cassert>

namespace fly::undergrowth {
namespace {
V3 azimuth(double t) {
    return {std::cos(t), std::sin(t), 0.};
}

uint32_t pair(double a, double b) {
    auto part = [](double t) {
        return uint32_t(std::lround(32767. * std::clamp(t, -1., 1.))) & 65535u;
    };
    return part(a) | (part(b) << 16);
}

uint32_t rgba(V3 c, double a) {
    auto part = [](double v) { return uint32_t(std::clamp(255. * v + .5, 0., 255.)); };
    return part(c.x) | (part(c.y) << 8) | (part(c.z) << 16) | (part(a) << 24);
}

// Integrate cosine-weighted projected area over the upper hemisphere
// before applying any instance transform. Average |w.n| for a horizontal
// blade is 2/3. For an upright blade it is 4/(3*pi).
struct Aperture {
    V3 moment{};
    double area{}, spread{};

    void add(V3 p, V3 q, V3 r, double transmission) {
        V3 n = cross(q - p, r - p);
        double size = length(n);
        if (size < 1.e-12) {
            return;
        }
        double c = std::min(1., std::abs(n.z) / size);
        double mean = (4. / (3. * pi)) * (std::sqrt(1. - c * c) + c * std::asin(c));
        double mass = .5 * size * mean * (1. - .33 * transmission);
        V3 centre = (p + q + r) / 3.;
        area += mass;
        moment += centre * mass;
        spread += dot(centre, centre) * mass;
    }

    Vertex quadrature() const {
        assert(area > 0.);
        auto c = moment / area;
        double r = std::sqrt(std::max(.0001, spread / area - dot(c, c)));
        return {pair(c.x, c.y), pair(c.z, r), std::bit_cast<uint32_t>(float(area)), 0};
    }
};

struct Specimen {
    Library &lib;
    uint32_t start;
    branches::detail::Random rng;
    bool record;
    double radius = 0.;
    std::array<Aperture, 5> zones{};
    int group = 0;

    int tip(V3 p, V3 n, V3 pigment, double translucence, double shade = 1., double across = 1.,
            double station = 0.) {
        double flex = std::max(0., p.z + .20 * std::hypot(p.x, p.y));
        assert(length(p) < .98);
        radius = std::max(radius, length(p) + .112 * flex + .0002);
        int index = int(lib.vertices.size() - start);
        double dome = .36 + .64 * std::clamp(3.1 * p.z + .17, 0., 1.);
        lib.vertices.push_back({pair(p.x, p.y),
                                pair(p.z, 0.) |
                                    (uint32_t(std::lround(127.5 * (1. + across))) << 16) |
                                    (uint32_t(std::lround(255. * station)) << 24),
                                rgba(unit(n, zenith) * .5 + V3{.5, .5, .5}, dome),
                                rgba(pigment * (3. * shade), translucence)});
        return index;
    }

    void tri(int a, int b, int c) {
        auto position = [&](int i) {
            auto &v = lib.vertices[start + i];
            return V3{double(int16_t(v.xy)), double(int16_t(v.xy >> 16)),
                      double(int16_t(v.heightVeins))} /
                   32767.;
        };
        zones[group].add(position(a), position(b), position(c),
                         double(lib.vertices[start + a].pigment >> 24) / 255.);
        if (record) {
            for (int i : {a, b, c}) {
                assert(i >= 0 && i < int(lib.vertices.size() - start) && i <= UINT16_MAX);
                lib.indices.push_back(uint16_t(i));
            }
        }
    }

    void join(int a, int b, int c, int d) {
        tri(a, b, c);
        tri(c, b, d);
    }

    // A three-sided stem carries the actual nodes of the leaf blades.
    int node(V3 p, V3 along, double radiusAtNode, V3 color, int previous) {
        auto x = unit(cross(along, north), east);
        auto y = unit(cross(along, x), north);
        int first = int(lib.vertices.size() - start);
        for (int k = 0; k < 3; ++k) {
            V3 n = x * std::cos(2. * pi * k / 3.) + y * std::sin(2. * pi * k / 3.);
            tip(p + n * radiusAtNode, n, color, .08);
            int next = (k + 1) % 3;
            if (previous >= 0 && k > 0) {
                join(previous + k - 1, previous + k, first + k - 1, first + k);
            }
            if (previous >= 0 && next == 0) {
                join(previous + k, previous, first + k, first);
            }
        }
        return first;
    }

    // Fold the opposing blade halves around an elevated midrib. Edge
    // curvature and dorsal illumination survive even at a grazing angle.
    void lamina(V3 base, V3 axis, double width, double turn, V3 hue, bool pointed) {
        V3 along = unit(axis, east);
        V3 side = unit(cross(zenith, along), north);
        V3 upper = cross(along, side);
        side = side * std::cos(turn) + upper * std::sin(turn);
        upper = cross(along, side);
        double arch = (.04 + .125 * rng()) * length(axis);
        double fold = (.07 + .15 * rng()) * width;
        // Use the short spur as the petiole. Broad leaves end in a
        // narrow drip tip. The more acute pinnae have one shoulder.
        int last = tip(base, upper - along * .35, hue, .7, .76, 0., 0.);
        for (int i = 0; i < (pointed ? 1 : 3); ++i) {
            double u = pointed ? .43 : .18 + .29 * i;
            double breadth = pointed ? 1. : i == 0 ? .72 : i == 1 ? 1. : .65;
            V3 centre = base + axis * u + upper * (4. * u * (1. - u) * arch);
            V3 n = upper - along * (4. * (1. - 2. * u) * arch / length(axis));
            V3 edge = side * (width * breadth);
            int next = tip(centre + edge - upper * (fold * breadth), n + side * .37, hue, .75, .93,
                           breadth, u);
            tip(centre + upper * (.043 * width), n, hue, .79, 1.08, 0., u);
            tip(centre - edge - upper * (fold * breadth), n - side * .37, hue, .74, .91, -breadth,
                u);
            if (!i) {
                tri(last, next + 1, next);
                tri(last, next + 2, next + 1);
            } else {
                join(last, last + 1, next, next + 1);
                join(last + 1, last + 2, next + 1, next + 2);
            }
            last = next;
        }
        int end = tip(base + axis, upper + along * .48, hue, .77, 1.14, 0., 1.);
        tri(last, last + 1, end);
        tri(last + 1, last + 2, end);
    }

    void bilberry() {
        double phase = 2. * pi * rng();
        V3 spread = azimuth(phase);
        for (int j = 0; j < 5; ++j) {
            group = j;
            double theta = j * 2.399963 + phase + .32 * rng.signedUnit();
            double extent = .15 + .19 * rng();
            double gap = .06 + .144 * rng();
            V3 axis = azimuth(theta), side = cross(zenith, axis);
            V3 stem = axis * gap + spread * .035 + zenith * extent;
            V3 arch = side * (.053 * rng.signedUnit()) + axis * .031;
            V3 base = -.032 * zenith;
            V3 prev = base;
            int first = node(base, stem, .0034, {.089, .061, .017}, -1);
            double bearing = theta + rng.signedUnit() * 1.8;
            for (int k = 0; k < 8; ++k) {
                double t = .27 + .73 * k / 7.;
                V3 p = base + t * stem + arch * (t * (1. - t) * 4.) + azimuth(bearing) * .0027;
                first = node(p, p - prev, .0028 - .00184 * t, {.073, .108, .015}, first);
                double l = .018 + .012 * rng();
                auto radial = azimuth(bearing + .44 * rng.signedUnit());
                V3 axisLeaf = unit(radial + zenith * (.22 + .42 * rng.signedUnit() + t * t * .52) +
                                   axis * .26);
                V3 hue =
                    V3{.049, .082, .012} * (.72 + .52 * rng()) + V3{.026, .035, .006} * (t * t * t);
                lamina(p, axisLeaf * l, l * (.251 + .11 * rng()), .62 * rng.signedUnit(), hue,
                       false);
                if (k == 2 || k == 4) {
                    // Lateral shoots rise outside the leaf fan. Keep the
                    // fork exactly on the same axial node as the petiole.
                    V3 twigDir = unit(side * (k == 2 ? 1. : -1.) + zenith * (.53 + .67 * rng()) +
                                      axis * .38);
                    V3 origin = p;
                    int twig = node(origin, twigDir, .00165, {.076, .12, .018}, -1);
                    for (int branch = 0; branch < 3; ++branch) {
                        auto next =
                            p + twigDir * (.018 * (branch + 1)) + zenith * (.005 * branch * branch);
                        twig = node(next, next - origin, .0014 - .0003 * branch, {.071, .113, .017},
                                    twig);
                        V3 growth =
                            unit(twigDir + axis * (branch % 2 ? 1.52 : -1.52) + zenith * .17);
                        double len = .015 + .013 * rng();
                        lamina(next, growth * len, len * .31, .4 * rng.signedUnit(), hue, false);
                        origin = next;
                    }
                }
                prev = p;
                bearing += pi + .14 * rng.signedUnit();
            }
        }
    }

    void bracken() {
        double phase = 2. * pi * rng();
        for (int j = 0; j < 5; ++j) {
            group = j;
            double t = phase + j * 2.399963 + .3 * rng.signedUnit();
            V3 axis = azimuth(t), right = cross(zenith, axis);
            V3 body = axis * (.18 + .20 * rng()) + zenith * (.082 + .25 * rng());
            V3 arch = zenith * (.086 + .043 * rng()) + right * (.05 * rng.signedUnit());
            V3 base = -.032 * zenith;
            int first = -1;
            for (int k = 0; k <= 9; k++) {
                double u = k == 0 ? 0. : .21 + .79 * (k - 1) / 8.;
                V3 p = base + body * u + arch * (4. * u * (1. - u));
                V3 tangent = unit(body + arch * (4. - 8. * u));
                V3 n = unit(cross(tangent, right), zenith);
                double width = .0033 * (1.13 - .84 * u);
                int a = tip(p + right * width, n, {.086, .12, .021}, .51);
                tip(p - right * width, n, {.078, .11, .015}, .48);
                if (k) {
                    join(first, first + 1, a, a + 1);
                }
                first = a;
                if (!k) {
                    continue;
                }
                double lengthScale = (1. - .86 * std::pow(u, 2.4)) * (.063 + .038 * rng());
                auto hue = V3{.061, .094, .023} * (.65 + .46 * rng() + u * .33);
                for (double sign : {-1., 1.}) {
                    V3 l = right * sign + tangent * (.43 + .58 * u) +
                           zenith * (.32 * rng.signedUnit());
                    lamina(p, unit(l) * lengthScale, .005 + .009 * (1. - u), .23 * rng.signedUnit(),
                           hue, true);
                }
            }
        }
    }

    void graminoid() {
        double phase = 2. * pi * rng();
        for (int j = 0; j < 22; ++j) {
            group = j % 5;
            V3 axis = azimuth(phase + j * 2.4 + .84 * rng());
            V3 right = cross(zenith, axis);
            double r = rng();
            double width = .0019 + .0039 * rng();
            V3 hue = (j < 4 ? V3{.186, .117, .038} : V3{.084, .113, .024}) * (.57 + .65 * rng());
            V3 run = axis * (.02 + .16 * r);
            V3 rise = zenith * ((.10 + .17 * rng()) * (1. - .60 * r * r));
            int first = -1;
            for (int i = 0; i < 4; i++) {
                double u = i / 3.;
                V3 p = run * (.05 + .95 * u * u) + rise * u -
                       zenith * (.024 - .06 * r * u * (1. - u) * 4.);
                V3 n =
                    unit(zenith * (.12 + u * u * 1.25) - axis + right * (.31 * rng.signedUnit()));
                if (i == 3) {
                    tri(first, first + 1, tip(p, n, hue, .79, 1.15));
                } else {
                    V3 w = right * (width * (1. - .72 * u * u));
                    int a = tip(p + w, n - right * .19, hue, .64, .65 + .45 * u);
                    tip(p - w, n + right * .19, hue, .68, .77 + .38 * u);
                    if (i) {
                        join(first, first + 1, a, a + 1);
                    }
                    first = a;
                }
            }
        }
    }
};
} // namespace

Library grow() {
    Library lib;
    lib.vertices.reserve(16'384);
    for (auto k : {dwarf, fern, tussock}) {
        auto &form = lib.forms[k];
        form = {uint32_t(lib.vertices.size()), 0, uint32_t(lib.indices.size()), 0, 0};
        for (int i = 0; i < variants; ++i) {
            auto start = uint32_t(lib.vertices.size());
            Specimen plant{lib, start, {0xce45bf1u + uint32_t(k * variants + i) * 25577u}, i == 0};
            if (k == dwarf) {
                plant.bilberry();
            } else if (k == fern) {
                plant.bracken();
            } else {
                plant.graminoid();
            }
            // The five area samples follow the last indexed vertex.
            for (auto &zone : plant.zones) {
                lib.vertices.push_back(zone.quadrature());
            }
            uint32_t count = uint32_t(lib.vertices.size()) - start;
            if (!i) {
                form.vertexCount = count;
            }
            assert(count == form.vertexCount);
            form.radius = std::max(form.radius, float(plant.radius));
        }
        form.indexCount = uint32_t(lib.indices.size()) - form.firstIndex;
    }
    return lib;
}
} // namespace fly::undergrowth
