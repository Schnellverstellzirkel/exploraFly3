#include "ground_flora.hpp"
#include "branches_private.hpp"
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

struct Specimen {
    Library &lib;
    uint32_t start;
    branches::detail::Random rng;
    bool record;
    double radius = 0.;

    int tip(V3 p, V3 n, V3 pigment, double translucence, double shade = 1.) {
        double flex = std::max(0., p.z + .20 * std::hypot(p.x, p.y));
        assert(length(p) < .98);
        radius = std::max(radius, length(p) + .112 * flex + .0002);
        int index = int(lib.vertices.size() - start);
        double dome = .36 + .64 * std::clamp(3.1 * p.z + .17, 0., 1.);
        lib.vertices.push_back({pair(p.x, p.y), pair(p.z, flex),
                                rgba(unit(n, zenith) * .5 + V3{.5, .5, .5}, dome),
                                rgba(pigment * (3. * shade), translucence)});
        return index;
    }

    void tri(int a, int b, int c) {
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
        V3 bend = base + axis * .50 + upper * arch;
        int a = tip(base, upper + along * (-.30), hue, .71, .64);
        int b = tip(bend + side * width - upper * fold, upper + side * .36, hue, .76, .87);
        int c = tip(bend + upper * .0012, upper, hue, .84, 1.21);
        int d = tip(bend - side * width - upper * fold, upper - side * .36, hue, .72, .83);
        tri(a, c, b);
        tri(a, d, c);
        if (pointed) {
            int e = tip(base + axis, upper + along * .46, hue, .78, 1.12);
            tri(b, c, e);
            tri(c, d, e);
        } else {
            V3 outer = base + axis * .82 + upper * (.60 * arch);
            int e = tip(outer + side * (width * .69) - upper * fold,
                        upper + side * .28 + along * .25, hue, .78);
            int f = tip(outer - side * (width * .69) - upper * fold,
                        upper - side * .28 + along * .25, hue, .74);
            int g = tip(base + axis, upper + along * .49, hue, .83, 1.12);
            tri(b, c, e);
            tri(c, f, e);
            tri(c, d, f);
            tri(e, f, g);
        }
    }

    void bilberry() {
        double phase = 2. * pi * rng();
        V3 spread = azimuth(phase);
        for (int j = 0; j < 5; ++j) {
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
                double l = .031 + .023 * rng();
                auto radial = azimuth(bearing + .44 * rng.signedUnit());
                V3 axisLeaf = unit(radial + zenith * (.22 + .42 * rng.signedUnit() + t * t * .52) +
                                   axis * .26);
                V3 hue =
                    V3{.052, .083, .012} * (.76 + .41 * rng()) + V3{.034, .022, .006} * (t * t * t);
                lamina(p, axisLeaf * l, l * (.251 + .11 * rng()), .62 * rng.signedUnit(), hue,
                       false);
                prev = p;
                bearing += pi + .14 * rng.signedUnit();
            }
        }
    }

    void bracken() {
        double phase = 2. * pi * rng();
        for (int j = 0; j < 5; ++j) {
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
