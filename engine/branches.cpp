#include "branches_private.hpp"
#include <cassert>
#include <memory>

namespace fly::branches {
namespace {
using namespace detail;

// Work in metres on the template, then scale to the surveyed crown.
constexpr double height = 16.;
constexpr double radius[] = {2.35, 2.45, 2.8};
constexpr double crownBase[speciesCount][variants] = {
    {.19, .29, .408, .51}, {.371, .48, .566, .67}, {.155, .218, .29, .408}};
// Relative displacement at the top, and crown aspect along the direction
// of that displacement. Width growth is shared across the whole leader.
constexpr double leaderDrift[speciesCount][variants] = {
    {.045, .18, .115, .085}, {.16, .07, .11, .21}, {.32, .394, .18, .275}};
constexpr double eccentricity[speciesCount][variants] = {
    {.11, -.07, .035, .095}, {-.12, .09, .04, -.04}, {-.12, .075, .13, -.09}};
constexpr double crownTaper[variants] = {.53, .385, .705, .49};

struct Sample {
    V3 p, normal;
    double u, v, tint;
    int tile;
    V3 probe{};
};

// Integrate optical depth in a small transient volume around one tree.
// Reuse this solution for all its LODs. Store the hemispheric mean
// and one directional gradient per vertex for the runtime sky and sun.
struct Field {
    static constexpr int n = 20, h = 40, count = n * n * h;
    static constexpr double step = .45;
    float density[count], transmission[count], halfDepth[5][count];
    double sprayDepth;
    F4 light[count];

    template <class Fn> static void cell(V3 p, Fn op) {
        V3 q = p / step + V3{(n - 1) * .5, (n - 1) * .5, 1};
        int x = std::clamp(int(q.x), 0, n - 2);
        int y = std::clamp(int(q.y), 0, n - 2);
        int z = std::clamp(int(q.z), 0, h - 2);
        double tx = std::clamp(q.x - x, 0., 1.), ty = std::clamp(q.y - y, 0., 1.);
        double tz = std::clamp(q.z - z, 0., 1.);
        for (int k = 0; k < 8; ++k) {
            double w = (k & 1 ? tx : 1 - tx) * (k & 2 ? ty : 1 - ty) * (k & 4 ? tz : 1 - tz);
            op(((z + (k >> 2)) * n + y + ((k >> 1) & 1)) * n + x + (k & 1), w);
        }
    }

    F4 at(V3 p) const {
        F4 result{};
        double total = 0.;
        cell(p, [&](int i, double w) {
            // Light at vegetation, conditioned on an occupied point.
            // One mean spray regularizes empty cells at the silhouette.
            w *= density[i] + sprayDepth;
            total += w;
            result.x += light[i].x * float(w);
            result.y += light[i].y * float(w);
            result.z += light[i].z * float(w);
            result.w += light[i].w * float(w);
        });
        return pack(result.xyz() / total, result.w / total);
    }

    void sweep(int dx, int dy, int dz, double weight, double xyScale) {
        V3 d = unit(V3{double(dx), double(dy), double(dz)});
        // Horizontal fit with the covariance of the sampled hemisphere.
        // Match the zenith ray exactly in the zero-mean (z³ - 1/4) basis.
        double vertical = ((dx || dy) ? -weight : 1. - weight) * (4. / 3.);
        F4 fit = pack(V3{xyScale * d.x * weight, xyScale * d.y * weight, vertical}, weight);
        const auto *attenuation = halfDepth[dx * dx + dy * dy + 3 * dz - 1];
        const int stride = (dz * n + dy) * n + dx;
        for (int z = h - 1; z >= 0; --z) {
            for (int j = 0; j < n; ++j) {
                int y = dy > 0 ? n - 1 - j : j;
                bool outside = z + dz >= h || y + dy < 0 || y + dy >= n;
                for (int k = 0; k < n; ++k) {
                    int x = dx > 0 ? n - 1 - k : k;
                    int i = (z * n + y) * n + x;
                    bool edgeCell = outside || x + dx < 0 || x + dx >= n;
                    float t = (edgeCell ? 1.f : transmission[i + stride]) * attenuation[i];
                    transmission[i] = t * attenuation[i];
                    light[i].x += fit.x * t;
                    light[i].y += fit.y * t;
                    light[i].z += fit.z * t;
                    light[i].w += fit.w * t;
                }
            }
        }
    }

    void solve(const Sample *vertices, const uint16_t *idx, size_t countIndices,
               const Cover &cover, double clumping) {
        std::fill_n(density, count, 0.f);
        std::fill_n(light, count, F4{});
        double area = 0., areaZ = 0.;
        int sprays = 0;
        sprayDepth = 0.;
        for (size_t i = 0; i < countIndices; i += 3) {
            const Sample &a = vertices[idx[i]];
            V3 b = vertices[idx[i + 1]].p, c = vertices[idx[i + 2]].p;
            // A two-sided patch projects half its area on average.
            // Stems occlude only once, on their outward faces. Cropping
            // transparent strips leaves the occupied area unchanged.
            double run = 2. * std::abs(a.u - .5);
            V3 normal = cross(b - a.p, c - a.p);
            double fill = a.tint <= 0 ? .5 : cover[a.tile].coverage / run;
            double size = length(normal) * fill;
            double depth = .25 * size / (step * step);
            if (a.tint > 0) {
                // Neighbouring tufts on one shoot share gaps. Calibrate
                // this unresolved overlap against the projected union.
                depth *= clumping;
                sprayDepth += depth;
                // The first triangle of each spray starts at its left root.
                sprays += a.v == 0. && a.u < .5;
            }
            area += size;
            areaZ += std::abs(normal.z) * fill;
            cell((a.p + b + c) / 3., [&](int j, double w) { density[j] += float(depth * w); });
        }
        sprayDepth /= sprays;
        // Projected area changes with incidence. Fit the lowest even
        // polynomial in cos(elevation from zenith) with the measured
        // vertical projection and the exact isotropic mean.
        for (int k = 0; k < 5; ++k) {
            int length2 = k < 2 ? k + 1 : k - 1;
            double mu2 = k < 2 ? 0. : 1. / length2;
            double directional = 1. + (2. * areaZ / area - 1.) * (1.5 * mu2 - .5);
            float path = -.5f * std::sqrt(float(length2)) * float(directional);
            for (int i = 0; i < count; ++i) {
                halfDepth[k][i] = std::exp(path * density[i]);
            }
        }
        // Three rings, exact first and third moments under a uniform
        // hemisphere. The middle ring mixes cube edges and corners.
        constexpr double z = .5 * (.7071067811865475 + .5773502691896258);
        constexpr double z3 = .5 * (.35355339059327373 + .19245008972987526);
        constexpr double middle = .25 / (z - z3);
        constexpr double top = .5 - middle * z;
        constexpr double xyScale = 2. / (1. - top - middle * 5. / 12.);
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                if (!x && !y) {
                    continue;
                }
                sweep(x, y, 0, (1. - middle - top) / 8., xyScale);
                sweep(x, y, 1, middle / 8., xyScale);
            }
        }
        sweep(0, 0, 1, top, xyScale);
    }
};

uint32_t signedCode(double t, int range) {
    return uint32_t(int(std::round(std::clamp(t, -1., 1.) * range))) & uint32_t(2 * range + 1);
}

Vertex encode(const Sample &v, double r, F4 fit) {
    // Leaves share the direction of their visibility gradient. Wood
    // needs its geometric normal, leaving a signed axial coefficient.
    V3 normal = v.tint > 0 ? unit(fit.xyz(), v.normal) : v.normal;
    double slope = v.tint > 0 ? length(fit.xyz()) / 1.5 : .5 + .375 * fit.z;
    slope = std::clamp(slope, 0., 1.);
    uint32_t xy = signedCode(v.p.x / (1.5 * r), 32767) | signedCode(v.p.y / (1.5 * r), 32767) << 16;
    uint32_t z = signedCode(v.p.z / (height * 1.125), 32767) |
                 uint32_t(std::clamp(fit.w, 0.f, 1.f) * 255 + .5f) << 16 |
                 uint32_t(slope * 255 + .5) << 24;
    uint32_t n = signedCode(normal.x, 127) | signedCode(normal.y, 127) << 8 |
                 signedCode(normal.z, 127) << 16 | signedCode(v.tint, 127) << 24;
    auto uv = [](int cell, double t) {
        return uint32_t((cell * tileSize + edge + extent * t) * (65535. / Library::width) + .5);
    };
    return {xy, z, n, uv(v.tile & 3, v.u) | uv(v.tile >> 2, v.v) << 16};
}

// Position along the actual discrete centreline, so short side shoots
// stay attached even after reducing the parent to only a few spans.
template <class Position> V3 centre(Position point, double t, int spans) {
    double s = t * spans;
    int i = std::clamp(int(s), 0, spans - 1);
    return point(double(i) / spans) * (i + 1 - s) + point(double(i + 1) / spans) * (s - i);
}

struct Limb {
    V3 a, b, bend, width;
    V3 curl{};

    V3 point(double side, double t) const {
        return a + (b - a) * t + 4. * t * (1. - t) * (bend + (2. * t - 1.) * curl) + width * side;
    }

    V3 stem(double t, int spans) const {
        return centre([&](double v) { return point(0., v); }, t, spans);
    }

    Limb child(Offshoot o, double roll, double drift, double drop, int spans) const {
        V3 up = unit(cross(b - a, width), zenith);
        V3 root = stem(o.start, spans);
        V3 end = point(o.x, o.y) + drift * up;
        V3 dir = unit(end - root);
        V3 lateral = unit(cross(up, dir));
        V3 side = lateral * std::cos(roll) + cross(dir, lateral) * std::sin(roll);
        return {root, end, -drop * zenith, side * (o.width * length(width))};
    }
};

struct Trunk {
    V3 lean, arc;
    double radius;

    V3 point(double t) const { return (height * zenith + lean + arc * (4. * (1. - t))) * t; }

    double at(double t) const {
        double base = std::max(0., 1. - 19. * std::max(t, 0.));
        return radius * std::sqrt(std::max(.0001, 1. - t)) * (1. + .53 * base * base);
    }
};

struct Builder {
    Library &lib;
    const Cover &cover;
    Field &field;
    std::vector<Sample> points;
    Species species;
    int lod;
    bool hillCountry{};

    void triangle(int a, int b, int c) {
        assert(points.size() <= UINT16_MAX);
        lib.indices.push_back(uint16_t(a));
        lib.indices.push_back(uint16_t(b));
        lib.indices.push_back(uint16_t(c));
    }

    // A transported frame avoids cracks between rings on leaning trunks.
    template <class Position, class Taper>
    void tube(Position at, Taper thickness, int sides, int spans, bool main = false,
              double socket = 0.) {
        // A conifer limb can be a metre long and only centimetres across.
        // Match the bark texel scale around the limb to the span along it.
        bool limb = !main && !hillCountry && species != birch;
        double scale = limb ? std::min(1., pi * thickness(0.) * spans / length(at(1.) - at(0.))) : 1.;
        double phase = limb ? (.5 + .5 * std::sin(at(0.).z * 35.)) * (1. - scale) : 0.;
        V3 x = east;
        int previous = 0;
        // A fork can lie within the final span. Keep a section there
        // before closing the tip, on the same chord as the daughter.
        int last = spans + (socket > 0.);
        for (int j = 0; j <= last; ++j) {
            bool junction = j == spans && socket > 0.;
            double t = junction ? socket : double(std::min(j, spans)) / spans;
            V3 p = junction ? centre(at, t, spans) : at(t);
            V3 z = unit(at(t + .001) - at(t - .001), zenith);
            V3 y = unit(cross(z, x), north);
            x = unit(cross(y, z));
            int first = int(points.size());
            double tint = main ? -.8 : limb ? -.33 - .09 * t : -.4;
            if (j == last) {
                points.push_back({p, z, phase + .5 * scale, double(j % 2), tint, bark(species)});
                for (int i = 0; i < sides; ++i) {
                    triangle(previous + i, previous + i + 1, first);
                }
                break;
            }
            double r = thickness(t);
            for (int i = 0; i <= sides; ++i) {
                double angle = (2 * pi / sides) * (i % sides);
                V3 normal = x * std::cos(angle) + y * std::sin(angle);
                double lobe = main ? 1. + .069 * std::cos(5. * angle + 2. * t) : 1.;
                double u = double(i) / sides;
                if (limb) {
                    u = phase + scale * (1. - std::abs(2. * u - 1.));
                }
                points.push_back({p + r * lobe * normal, normal, u, double(j % 2), tint,
                                  bark(species)});
                if (i && j) {
                    triangle(previous + i - 1, previous + i, first + i - 1);
                    triangle(previous + i, first + i, first + i - 1);
                }
            }
            previous = first;
        }
    }

    void woody(Limb l, double r, int sides, int spans, double socket = 0.) {
        // The coarsest level already replaces each group of shoots by
        // one masked strip. Retain the section only on resolved forks.
        if (lod == levels - 1) {
            socket = 0.;
        }
        auto taper = [&](double t) {
            // The last daughter carries about half the parent radius.
            // Vary section area linearly up to that attachment.
            if (socket > 0.) {
                return r * std::sqrt(1. - .75 * t);
            }
            double growth = !hillCountry && species != birch ? 1. + .43 * t : 1.;
            return r * (1. - t) * growth;
        };
        tube([&](double t) { return l.point(0., t); }, taper, sides, spans, false, socket);
    }

    // Bend two sides of the same shoot down from a central twig. Keep
    // the original four triangles, area and socket endpoint ordering.
    void folded(Limb l, V3 outward, int tile, double tint) {
        int i = int(points.size());
        double half = cover[tile].half;
        V3 axis = unit(l.b - l.a);
        V3 down = unit(cross(l.width, axis));
        if ((down.z > 0.) == (species == spruce)) {
            down = -down;
        }
        double sine = species == spruce ? .53 : .42;
        V3 fall = down * (half * length(l.width) * sine);
        V3 wing = l.width * std::sqrt(1. - sine * sine);
        auto row = [&](double side, double t) {
            double u = side * half;
            V3 lateral = u * wing + std::abs(side) * fall;
            V3 p = (t > .5 ? l.b : l.a) + lateral;
            V3 probe = l.a + (l.b - l.a) * ((1. + t) / 3.) + .42 * lateral;
            V3 n = unit(outward + (.64 * t - .27) * axis + zenith * (.15 + .35 * t));
            points.push_back({p, n, u + .5, t, tint * (.86 + .24 * t), tile, probe});
        };
        row(-1., 0.);
        row(1., 0.);
        row(0., 0.);
        row(0., 1.);
        row(-1., 1.);
        row(1., 1.);
        // Start each triangle on an outer edge so the optical integral
        // sees the full supported width, including at the crease.
        triangle(i, i + 2, i + 4);
        triangle(i + 4, i + 2, i + 3);
        triangle(i + 1, i + 5, i + 2);
        triangle(i + 5, i + 3, i + 2);
    }

    void blade(Limb l, V3 outward, int tile, double tint, int bands) {
        if (!hillCountry && lod == 0 && (tile & 3) < 2) {
            lib.sockets.push_back({uint32_t(lib.vertices.size() + points.size()),
                                   uint16_t(2 * (bands + 1)), uint16_t(tile)});
            if (species != birch && bands == 2) {
                folded(l, outward, tile, tint);
                return;
            }
        }
        V3 w = unit(l.width), tip = unit(l.b - l.a);
        for (int j = 0; j <= bands; ++j) {
            double t = double(j) / bands;
            V3 normal = outward + (.64 * t - .27) * tip + zenith * (.15 + .35 * t);
            int i = int(points.size());
            const auto &mask = cover[tile];
            double bound = bands == 1 ? mask.half : j == 0 ? mask.root : j == 2 ? mask.tip : .5;
            for (int k = 0; k < 2; ++k) {
                double side = k ? bound : -bound;
                V3 p = l.point(side, t);
                // Fold along the diagonal. Each end stays centred on the
                // parent stem, and the shared edge passes through the
                // middle of the parabola even at two triangles per strip.
                if (bands == 1) {
                    p += (k == j ? -1. : 1.) * l.bend;
                }
                V3 n = unit(normal + side * w);
                // Terminal shoots use the centroid of each linear basis.
                // Larger strips span several voxels. Match the second
                // moments of their masked support without probing empty
                // corners beyond the foliage.
                double along = lod == 0 ? 1. / 3. : mask.probeLength;
                double lateral = lod == 0 ? side / 3. : (k ? mask.probeWidth : -mask.probeWidth);
                double v = t + (j == 0 ? 1. : j == bands ? -1. : 0.) * (.5 - .5 * along) / bands;
                V3 probe = l.point(lateral, v);
                points.push_back({p, n, side + .5, t, tint * (.86 + .24 * t), tile, probe});
            }
            if (j) {
                triangle(i - 2, i - 1, i);
                triangle(i, i - 1, i + 1);
            }
        }
    }

    void bough(Limb main, V3 radial, double weight, uint32_t seed) {
        Random random{seed};
        Random habit{seed ^ 0xc54358d7u};
        // A coarser branch skips these terminal shoots. Keep their
        // stream separate so the next branch still ends at the same tip.
        Random hanging{seed ^ 0xa82df691u};
        bool conifer = !hillCountry && species != birch;
        double lengthMain = length(main.b - main.a);
        double drop = species == spruce ? .15 : species == birch ? .19 : .021;
        double brightness = .8 + .083 * random.signedUnit();
        if (lod == 2) {
            main.b.z -= lengthMain * drop * .53;
            blade(main, radial, spray(species, 3), brightness, 1);
            return;
        }

        int mainSpans = lod == 0 ? 3 : lengthMain > 1.11 ? 2 : 1;
        if (conifer && lod == 0) {
            mainSpans += int(lengthMain > 1.10) + int(lengthMain > 1.90);
        }
        int mainSides = lod == 0 && lengthMain > 1.5 ? 4 : 3;
        woody(main, weight, mainSides, mainSpans);
        Random bud{seed ^ 0x31a69c3u};
        for (auto fan : fans(species)) {
            double hand = fan.x < 0. ? -1. : 1.;
            double roll = .68 * hand + .69 * random.signedUnit();
            double drift = .157 * lengthMain * random.signedUnit();
            double sag = (species == spruce ? .039 : species == birch ? -.05 : .018) * lengthMain;
            Limb branch = main.child(fan, roll, drift, sag, mainSpans);
            branch.b.z -= drop * lengthMain * std::min(.82, 3. * std::abs(fan.x));
            bool axial = conifer && fan.y == 1.;
            if (conifer) {
                if (axial) {
                    branch.b = main.b;
                } else {
                    branch.b += (.084 * lengthMain * habit.signedUnit()) * radial;
                    branch.b.z += (.10 * habit.signedUnit() - (species == spruce ? .056 : 0.)) *
                                  lengthMain;
                }
                branch.bend += (.062 * habit.signedUnit()) * main.width;
                branch.curl = (-.043 * lengthMain * habit()) * zenith;
            }
            double shade = brightness * (.985 + .07 * random.signedUnit());
            if (lod == 1) {
                blade(branch, radial, fan.tile, shade, 1);
                continue;
            }
            int spans = lengthMain > 1.18 ? 2 : 1;
            if (!axial) {
                woody(branch, weight * .39, 3, spans);
            }
            for (auto shoot : sprigs(species)) {
                double angle = .76 * bud.signedUnit();
                double offset = .059 * lengthMain * bud.signedUnit();
                double droop = .011 * lengthMain * (1. + bud.signedUnit());
                Limb sprig = branch.child(shoot, angle, offset, droop, spans);
                if (conifer) {
                    // The middle fan grows on the leader itself. Map
                    // both ends onto that curve, avoiding a second stem
                    // and a bare spike between the two profiles.
                    if (axial) {
                        auto at = [&](double t) {
                            return main.stem(std::lerp(fan.start, 1., t), mainSpans);
                        };
                        sprig.a = at(shoot.start);
                        sprig.b += at(shoot.y) - branch.point(0., shoot.y);
                    }
                    // The terminal shoot belongs to the actual tip. Only
                    // lateral shoots hang below their parent leader.
                    if (shoot.y == 1.) {
                        sprig.b = branch.b;
                    } else {
                        // Older secondary growth in spruce hangs below
                        // the leader. Pine retains ascending tip clusters.
                        V3 ray = sprig.b - sprig.a + (.064 * hanging.signedUnit()) * main.width;
                        V3 planar = unit(V3{ray.x, ray.y}, radial);
                        double age = 1. - main.a.z / height;
                        double pitch = species == spruce ? -.72 - .24 * hanging()
                                                         : .18 + .52 * hanging();
                        double load = species == spruce ? .55 + .52 * age - .24 * shoot.start
                                                        : .19 + .52 * shoot.start;
                        double blend = std::min(1., load * (.59 + .48 * hanging()));
                        double z = std::lerp(unit(ray).z, pitch, blend);
                        sprig.b = sprig.a + length(ray) * (planar * std::sqrt(1. - z * z) +
                                                          zenith * z);
                    }
                    V3 axis = unit(sprig.b - sprig.a);
                    sprig.width = length(sprig.width) *
                                  unit(sprig.width - axis * dot(sprig.width, axis));
                } else if (species == spruce || species == birch) {
                    sprig.b.z -= (.015 + .09 * bud()) * lengthMain;
                }
                bool wide = conifer ? length(cross(sprig.b - sprig.a, sprig.width)) >
                                          (species == spruce ? .133 : .156)
                                     : norm2(sprig.b - sprig.a) > .23;
                int bands = wide ? 2 : 1;
                blade(sprig, radial, shoot.tile, shade * (.96 + .11 * bud.signedUnit()), bands);
            }
        }
    }

    // The positions of all twelve terminal clumps are shared by all
    // resolutions. Each clump owns a sector of the crown and feeds one
    // ascending limb. Unlike a single-leader tree, no pole reaches the tip.
    void spreading(int variant) {
        Random rnd{0xafdf828u + 3127u * (species * variants + variant)};
        const bool scrub = species == spruce, tall = species == pine;
        double r = radius[species];
        double base = (scrub ? .036 : tall ? .24 : .103) + variant * (scrub ? .019 : .034);
        double lean = r * (.11 + .12 * rnd());
        V3 axis{rnd.signedUnit(), rnd.signedUnit()};
        V3 fork = height * (base + .11) * zenith + lean * axis;
        double calibre = r * (scrub ? .048 : tall ? .079 : .092);
        int trunkSteps = lod == 0 ? 8 : lod == 1 ? 4 : 3;
        V3 curve = r * .32 * cross(zenith, axis);
        constexpr double foot = -.04;
        if (lod == 0) {
            lib.stems[species][variant] = {fork.x / r, fork.y / r, curve.x / r, curve.y / r,
                                           foot, fork.z / height, calibre / r};
        }
        auto trunk = [&](double t) {
            return foot * height * (1 - t) * zenith + t * fork + t * (1. - t) * curve;
        };
        tube(
            trunk,
            [&](double t) { return calibre * (.63 + .27 * (1. - t) + .49 * std::exp(-14. * t)); },
            lod == 0   ? 10
            : lod == 1 ? 5
                       : 3,
            trunkSteps, true, .915);
        const int steps = lod == 0 ? 6 : lod == 1 ? 3 : 2;
        const int twigs = lod == 0 ? 4 : lod == 1 ? 2 : 1;
        double phase = rnd() * 2 * pi;
        auto ray = [](double a) { return V3{std::cos(a), std::sin(a)}; };
        for (int i = 0; i < 4; ++i) {
            double angle = phase + (.5 * pi) * (i + .17 * rnd.signedUnit());
            V3 out = ray(angle), side = cross(zenith, out);
            double split = base + (.268 + .126 * rnd.signedUnit()) * (1. - base);
            double lobe = r * (.34 + .1 * rnd.signedUnit());
            V3 origin = centre(trunk, .54 + .125 * i, trunkSteps);
            V3 joint = out * lobe + zenith * (height * split) + .5 * lean * axis;
            Limb arm{
                origin, joint, r * (.13 * side * rnd.signedUnit() - .12 * out + .10 * zenith), {}};
            if (lod == 0) {
                lib.stems[species][variant].limbs[i] = {joint.x / r, joint.y / r, joint.z / height,
                                                        arm.bend.x / r, arm.bend.y / r,
                                                        arm.bend.z / height};
            }
            woody(arm, .48 * calibre, lod == 0 ? 7 : 3, steps, .93);
            for (int j = 0; j < 3; ++j) {
                double theta = angle + .52 * (j - 1 + .35 * rnd.signedUnit());
                V3 radial = ray(theta), lateral = cross(zenith, radial);
                bool central = j == 1;
                double plan = central ? .23 + .17 * rnd() : .57 + .18 * rnd();
                double crown = central ? .978 + .016 * rnd.signedUnit()
                                       : (tall    ? .84
                                          : scrub ? .72
                                                  : .80) +
                                             .15 * rnd.signedUnit();
                if (i == 0 && central) {
                    crown = 1.;
                }
                double lengthScale = (1. - base);
                double tip = base + lengthScale * crown;
                V3 anchor = arm.stem(central ? .93 : .55 + .16 * j, steps);
                V3 elbow = radial * r * plan + zenith * height * (tip - .21 * lengthScale);
                Limb leader{
                    anchor, elbow, r * (.17 * lateral * rnd.signedUnit() + .10 * radial), {}};
                woody(leader, .275 * calibre, lod == 0 ? 5 : 3, twigs, .98);
                for (int k = 0; k < 5; ++k) {
                    double fan = theta + .63 * (k - 2.) + .40 * rnd.signedUnit();
                    double reach = (central ? .34 : .38) * r * (.72 + .35 * rnd());
                    V3 root = leader.stem(.34 + .16 * k, twigs);
                    double rise = k == 4 ? 0. : (.091 * (k - 4) + .065 * rnd.signedUnit());
                    V3 end = elbow + ray(fan) * reach;
                    end.z = height * (tip + rise * lengthScale);
                    double depth = r * (1.105 + .28 * rnd());
                    V3 dir = unit(end - root), twist = unit(cross(dir, zenith), lateral);
                    double roll = 1.28 * rnd.signedUnit();
                    V3 width =
                        depth * (twist * std::cos(roll) + cross(dir, twist) * std::sin(roll));
                    V3 bend = reach * (.18 * lateral * rnd.signedUnit() + .1 * zenith);
                    bough({root, end, bend, width}, radial, calibre * .13, rnd.state);
                }
            }
        }
    }

    void tree(int variant) {
        if (hillCountry) {
            spreading(variant);
            return;
        }
        Random rnd{0xb50254u + 3127u * (species * variants + variant)};
        double r = radius[species];
        double base = crownBase[species][variant];
        double crooked = species == spruce ? .125 : species == pine ? .225 : .28;
        Trunk trunk{{rnd.signedUnit(), rnd.signedUnit()},
                    {crooked * rnd.signedUnit(), crooked * rnd.signedUnit()},
                    r * (.052 - .0032 * variant)};
        V3 heading = unit(trunk.lean, east);
        trunk.lean = r * leaderDrift[species][variant] * heading;
        const int sides[] = {stemSides, 6, 3}, spans[] = {18, 8, 3};
        auto along = [](double t) { return 1.04 * t - .04; };
        tube([&](double t) { return trunk.point(along(t)); },
             [&](double t) { return trunk.at(along(t)); }, sides[lod], spans[lod], true);
        // Keep the clip plane between rings even after bending the local
        // frame and quantizing the vertices for boughs.vert.
        if (lod == 0) {
            for (int j = 0; j < 3; j++) {
                for (int i = 0; i <= stemSides; ++i) {
                    const auto &p = points[j * (stemSides + 1) + i];
                    assert(j < 2 ? p.p.z < .043 * height : p.p.z > .045 * height);
                }
            }
        }

        auto attach = [&](double t) {
            return centre([&](double v) { return trunk.point(along(v)); }, (t + .04) / 1.04,
                          spans[lod]);
        };
        // The broadleaf leaders break at different heights. A suppressed
        // fork finishes its own terminal shoots well below the apex.
        int forkSpans = lod == 2 ? 2 : 5;
        Limb fork[3]{};
        V3 leaders[3]{};
        if (species == birch) {
            for (int i = 0; i < 3; ++i) {
                double angle = 2. * pi * (i + .31 * rnd.signedUnit()) / 3.;
                V3 radial{std::cos(angle), std::sin(angle)};
                leaders[i] = radial;
                double root = base + (.125 * i - .12) * (1. - base);
                double tip = base + (.576 + .151 * i) * (1. - base);
                V3 end = .6 * trunk.point(tip) + .4 * tip * height * zenith +
                         (.32 + .26 * rnd()) * r * radial;
                V3 bend = r * (.11 * radial + .17 * rnd.signedUnit() * cross(zenith, radial));
                fork[i] = {attach(root), end, bend, {}};
                woody(fork[i], .052 - .008 * i, lod == 0 ? 6 : 3, forkSpans);
            }
        }
        // A loose set of whorls. Shoot survival and a random phase for each
        // growth interval keep the mature boughs from forming regular spokes.
        int rings = species == spruce ? 21 - variant : species == pine ? 14 : 17;
        for (int i = 0; i < rings; ++i) {
            double phase = rnd() * 2. * pi;
            int members = (species == spruce ? 4 : 3) + int(rnd() * 2.5);
            for (int j = 0; j < members; ++j) {
                double t = (i + .43 + .355 * rnd.signedUnit()) / rings;
                double z = base + (.975 - base) * t;
                double angle = phase + 2. * pi * (j + .28 * rnd.signedUnit()) / members;
                V3 radial{std::cos(angle), std::sin(angle)};
                // A fork carries its own smaller crown. Retain some shoots
                // on the central trunk and let the rest branch outward from
                // whichever leader was nearest to the original bud.
                int section = -1;
                if (species == birch && (i + 2 * j) % 3) {
                    for (int k = 0; k < 3; ++k) {
                        if (section < 0 || dot(radial, leaders[k]) > dot(radial, leaders[section])) {
                            section = k;
                        }
                    }
                    radial = unit(radial + (.32 + .15 * variant) * leaders[section]);
                }
                V3 side = cross(zenith, radial);
                double fullness = (species == spruce ? 1.01
                                   : species == pine ? .966
                                                     : 1.014) +
                                  .147 * rnd.signedUnit();
                double ellipse =
                    std::sqrt(std::max(.01, 1. - (1.85 * t - .865) * (1.85 * t - .865)));
                double profile = species == spruce ? std::pow(1. - t, crownTaper[variant]) : ellipse;
                double alongLean = dot(heading, radial);
                double growth =
                    1. + eccentricity[species][variant] * (2. * alongLean * alongLean - 1.);
                // Boughs from the inside of a bend have less distance
                // left to reach the illuminated crown surface.
                V3 start = section < 0 ? attach(z) : fork[section].stem(.121 + .857 * t, forkSpans);
                double shift = dot(section < 0 ? trunk.point(z) : start, radial) / r;
                double shelter = section < 0 ? .66 : .43;
                double reach = r * profile * (fullness * growth - shelter * shift * profile);
                if (species == birch) {
                    // Intersect the leader's horizontal ray with the allowed
                    // crown disk, leaving room for lateral shoots and leaves.
                    double extent = 1.14 * r;
                    double offset = dot(start, radial), across = dot(start, side);
                    reach = std::min(reach, std::sqrt(extent * extent - across * across) - offset);
                }
                double lift = species == spruce ? -.157 + .876 * t
                              : species == pine ? .139 + .77 * t
                                                : .49 + .65 * t;
                lift += .258 * rnd.signedUnit() + .19 * alongLean;
                double apex = height * (.995 - z);
                if (section >= 0) {
                    apex = fork[section].b.z + .085 * height - start.z;
                }
                V3 end = start + radial * reach + side * (.117 * reach * rnd.signedUnit());
                double desired = reach * lift;
                double ratio = std::max(0., desired / apex);
                end.z += desired / std::sqrt(std::sqrt(1. + ratio * ratio * ratio * ratio));
                double pitch = .56 * rnd.signedUnit() + (j % 2 ? .65 : -.65);
                V3 dir = unit(end - start);
                V3 lateral = unit(cross(zenith, dir));
                double breadth = (species == spruce ? 1.03 : species == pine ? 1.22 : 1.275) * reach;
                V3 width =
                    breadth * (lateral * std::cos(pitch) + cross(dir, lateral) * std::sin(pitch));
                double sag = species == spruce ? -.087 : species == pine ? -.103 : .089;
                V3 bend = (zenith * sag + side * (.137 * rnd.signedUnit())) * reach;
                double thick = std::min(trunk.at(z) * .62, .006 + .0085 * length(end - start));
                V3 curl{};
                if (species != birch) {
                    Random habit{rnd.state ^ 0x7f42c031u};
                    double age = 1. - t;
                    bend.z -= reach * age * (.032 + .089 * habit());
                    curl = reach * ((-.042 - .079 * habit()) * zenith +
                                    (.061 * habit.signedUnit()) * side);
                    thick *= .95 + .24 * habit.signedUnit();
                }
                bough({start, end, bend, width, curl}, radial, thick, rnd.state);
            }
        }
        for (int i = 0; i < 3; ++i) {
            double a = 2. * pi * i / 3.;
            V3 side{std::sin(a), -std::cos(a)};
            V3 f = cross(zenith, side);
            V3 end = trunk.point(1.) + .037 * f;
            Limb bud{attach(.945), end, .057 * f, side * .36};
            blade(bud, unit(zenith + f), spray(species, i & 1), .87, lod == 2 ? 1 : 2);
        }
        if (lod < 2) {
            // Broken lower whorls. Spruce retains a fringe of bare
            // twigs. Pine loses them earlier and birch often leaves
            // just a dark scar in the white bark.
            int num = species == spruce ? 27 : species == pine ? 14 : 4;
            for (int i = 0; i < num; ++i) {
                double t = (i + rnd()) / num;
                double z = base * (.27 + .72 * t);
                double a = rnd() * (2 * pi);
                double fraction = species == spruce ? 1. : species == pine ? .58 : .39;
                double reach = .112 + fraction * (.29 + rnd()) * t;
                V3 axis{std::cos(a), std::sin(a), -.35 + .34 * rnd.signedUnit()};
                V3 p = attach(z), q = p + axis * reach;
                V3 bend = (.085 * zenith + .124 * rnd.signedUnit() * cross(zenith, axis)) * reach;
                Limb stub{p, q, bend, {}};
                double diameter = .024 + .035 * rnd();
                woody(stub, .5 * diameter, 3, lod ? 1 : 2);
                if (lod || reach < .47 || species != spruce) {
                    continue;
                }
                V3 width = .25 * reach * cross(zenith, axis);
                for (int j = 0; j < 3; ++j) {
                    double f = .42 + .17 * j;
                    V3 tip = stub.point(0., f + .27) + width * (j % 2 ? 1. : -1.);
                    tip.z -= reach * (.07 + .05 * j);
                    woody({stub.stem(f, 2), tip, {}, {}}, diameter * .21, 3, 1);
                }
            }
        }
    }

    void emit(int variant, int level) {
        lod = level;
        points.clear();
        Draw &draw = lib.draw[species][variant][lod];
        draw.firstVertex = uint32_t(lib.vertices.size());
        draw.firstIndex = uint32_t(lib.indices.size());
        uint32_t start = uint32_t(lib.sockets.size());
        tree(variant);
        if (lod == 0) {
            lib.clusters[species][variant] = {start, uint32_t(lib.sockets.size()) - start};
        }
        draw.indexCount = uint32_t(lib.indices.size()) - draw.firstIndex;
        if (lod == 0) {
            double clumping = hillCountry || species == birch ? 1. : species == pine ? .80 : .87;
            field.solve(points.data(), lib.indices.data() + draw.firstIndex, draw.indexCount,
                        cover, clumping);
        }
        for (const Sample &v : points) {
            lib.vertices.push_back(
                encode(v, radius[species], field.at(v.tint < 0. ? v.p : v.probe)));
        }
    }
};
} // namespace

Library build(Habitat habitat) {
    Library lib;
    Cover cover = detail::makeAtlas(lib, habitat);
    auto field = std::make_unique<Field>();
    Builder b{lib, cover, *field};
    b.hillCountry = habitat == Habitat::hillCountry;
    b.points.reserve(22000);
    lib.vertices.reserve(220000);
    lib.indices.reserve(550000);
    for (auto s : {spruce, pine, birch}) {
        b.species = s;
        for (int variant = 0; variant < variants; ++variant) {
            for (int lod = 0; lod < levels; ++lod) {
                b.emit(variant, lod);
            }
        }
    }
    return lib;
}
} // namespace fly::branches
