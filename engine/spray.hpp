#pragma once
#include "needles.hpp"
#include <cassert>

namespace fly::branches::detail {
// Millimetres in a terminal shoot. +Y follows the axis, +X spans its
// nominal width. Reuse this surface both for drawing and reduction.
struct BladePoint {
    V3 p, normal;
    double light, warm, side, along;
    // On a strand p is the centre, normal is its tangent, side is its
    // signed radius in mm, and radial points away from the woody stem.
    V3 radial{};
    double lift{};

    V3 projection() const {
        return norm2(radial) > 0. ? p + side * unit(cross(normal, zenith)) : p;
    }
};

struct Spray {
    static constexpr double width = 240., lengthMM = 400.;
    std::vector<BladePoint> vertices;
    std::vector<uint16_t> indices;
    struct Tuft {
        V3 a, b;
        size_t first, end;
        double root, tip;
    };
    std::vector<Tuft> twigs;

    void join(unsigned a, unsigned b, unsigned c) {
        assert(std::max({a, b, c}) < vertices.size() && vertices.size() <= 65535);
        for (unsigned v : {a, b, c}) {
            indices.push_back(uint16_t(v));
        }
    }

    // Taper down to a twig at each leaf stalk. Triangular sections keep
    // the stalk visible from either side of the leaf and from below.
    void stem(V3 a, V3 b, double x, double y) {
        V3 w = unit(b - a), u = unit(cross(w, zenith), east), v = cross(w, u);
        unsigned first = unsigned(vertices.size());
        for (int i = 0; i < 3; i++) {
            V3 n = u * std::cos(i * 2. * pi / 3.) + v * std::sin(i * 2. * pi / 3.);
            vertices.push_back({a + n * x, n, -.78, .6, 0., 0.});
            vertices.push_back({b + n * y, n, -.98, .5, 0., 1.});
        }
        for (unsigned i = 0; i < 6; i += 2) {
            unsigned j = first + i, k = first + (i + 2) % 6;
            join(j, k, j + 1);
            join(j + 1, k, k + 1);
        }
    }

    void blade(V3 a, V3 b, V3 side, double breadth, double roll, Random &r) {
        V3 w = unit(b - a), v = unit(cross(side, w)), u = cross(w, v);
        V3 lateral = std::cos(roll) * u + std::sin(roll) * v;
        V3 n = cross(lateral, w);
        double light = .98 + .19 * r.signedUnit(), warm = .105 * r.signedUnit();
        if (r() < .068) {
            light *= 1.14;
            warm += .457;
        }
        double camber = .07 + .21 * r(), arc = .08 + .21 * r.signedUnit();
        double skew = .09 * r.signedUnit(), turn = .33 * r.signedUnit();
        double reach = length(b - a);
        auto emit = [&](double t, double s, double p) {
            double x = s * p * breadth * (.5 + s * skew);
            double bend = x * turn * (t - .46) + std::abs(x) * camber;
            V3 grad = w + n * (arc * (1. - 2. * t) + x * turn / reach);
            V3 axis = lateral + n * (turn * (t - .46) + s * camber);
            V3 q = a + t * (b - a) + n * (arc * reach * t * (1. - t) + bend) + lateral * x;
            vertices.push_back({q, unit(cross(axis, grad)), light, warm, s, t});
        };
        unsigned i = unsigned(vertices.size());
        emit(0., 0., 0.);
        for (double s : {-1., 0., 1.}) {
            emit(.18, s, .88);
        }
        for (double s : {-1., 0., 1.}) {
            emit(.42, s, 1.);
        }
        for (double s : {-1., 0., 1.}) {
            emit(.73, s, .59);
        }
        emit(1., 0., 0.);
        for (unsigned j = 0; j < 2; j++) {
            join(i, i + 2 + j, i + 1 + j);
            for (unsigned k : {i + 1 + j, i + 4 + j}) {
                join(k, k + 1, k + 3);
                join(k + 3, k + 1, k + 4);
            }
            join(i + 7 + j, i + 8 + j, i + 10);
        }
    }

    void birchShoot(int which) {
        Random r{0xdef5299u + uint32_t(which) * 0xb81507u};
        V3 tip{12. * r.signedUnit(), 343., 17. * r.signedUnit()};
        auto alternate = [&](V3 p, V3 q, int count) {
            V3 w = unit(q - p), u = unit(cross(w, zenith));
            for (int i = 0; i < count; i++) {
                double t = (i + .52 + .37 * r.signedUnit()) / count;
                V3 base = p + (q - p) * t;
                double sign = i % 2 ? 1. : -1.;
                V3 path = unit(u * sign + w * (.68 + .72 * r.signedUnit()) +
                               zenith * .68 * r.signedUnit());
                V3 d = unit(path + w * (.38 * r.signedUnit()));
                V3 root = base + path * (11. + 9. * r());
                double len = 31. + 19. * r(), widthMM = len * (.63 + .29 * r());
                double roll = 1.19 * r.signedUnit();
                V3 end = root + d * len;
                if (std::abs(end.x) > 110. || end.y > 394. || end.y < 11.) {
                    continue;
                }
                stem(base, root, .49, .35);
                blade(root, end, unit(cross(d, zenith)), widthMM, roll, r);
            }
        };
        stem({}, tip, 1.82, .77);
        for (int i = 0; i < 7; i++) {
            double t = (i + .5 + .28 * r.signedUnit()) / 7.;
            V3 p = tip * (.117 + .572 * t);
            V3 q = p + V3{(i % 2 ? 1. : -1.) * (68. - 21. * t), 89. + 26. * r.signedUnit(),
                          39. * r.signedUnit()};
            stem(p, q, 1.01, .54);
            alternate(p, q, 7 + int(r() * 3));
        }
        alternate(.33 * tip, tip, 12);
    }

    void coniferShoot(Species species, int which) {
        const bool paired = species == pine;
        const Needles &model = paired ? pineNeedles : spruceNeedles;
        Random r{0x74f3003u + uint32_t(spray(species, which)) * 0x126ad1u};
        auto wood = [&](V3 a, V3 b, double x, double y) {
            stem(a, b, x, y);
            twigs.push_back({a, b, vertices.size(), vertices.size(), x, y});
        };
        auto tuft = [&](V3 a, V3 b, double gain) {
            V3 axis = unit(b - a), u = unit(cross(axis, zenith)), v = cross(axis, u);
            auto turn = [&](V3 p) { return p.x * u + p.y * v + p.z * axis; };
            double calibre = model.stemRadius();
            wood(a, b, 1.18 * calibre, .69 * calibre);
            // A short woody bud caps the leader beyond the last insertion.
            stem(b, b + (paired ? 6. : 3.8) * axis, 1.32 * calibre, .29 * calibre);
            twigs.back().first = vertices.size();
            auto strand = [&](V3 base, V3 elbow, V3 end, V3 radial, double radius, double pigment) {
                V3 tangent = turn(unit(end - base));
                unsigned first = unsigned(vertices.size());
                auto ring = [&](V3 p, V3 t, double w) {
                    for (double s : {-w, w}) {
                        vertices.push_back({a + turn(p), t, gain * pigment, 0., s * radius,
                                            length(p - base) / 80., turn(radial)});
                    }
                };
                // Preserve the integrated width of the two measured
                // spans when replacing the short spruce elbow by a chord.
                ring(base, tangent, paired ? 1. : 1.09);
                if (paired) {
                    ring(elbow, turn(unit(elbow - base)), .98);
                }
                ring(end, tangent, paired ? .32 : .564);
                for (unsigned j = first; j + 2 < vertices.size(); j += 2) {
                    join(j, j + 1, j + 2);
                    join(j + 2, j + 1, j + 3);
                }
            };
            r(); // Fork the random stream for this single tuft.
            model.strands(length(b - a), r, strand);
            twigs.back().end = vertices.size();
        };
        // Grow laterals in three dimensions. Pine retains bare lengths
        // between its terminal fascicles, spruce carries another rank
        // of short needled side shoots off each lateral.
        V3 tip{7. * r.signedUnit(), paired ? 334. : 382., 17. * r.signedUnit()};
        double collar = paired ? .69 : .61;
        wood({}, tip * collar, paired ? 3.4 : 2.45, model.stemRadius());
        tuft(tip * collar, tip, 1.1);
        int count = paired ? 10 : 16;
        for (int j = 0; j < count; ++j) {
            double f = (j + .5 + .37 * r.signedUnit()) / count;
            double sign = j % 2 ? 1. : -1.;
            V3 p = tip * (.028 + .69 * f);
            double reach = (paired ? 59. : 96.) * (1. - .47 * f * f) * (.79 + .24 * r());
            double run = (114. - 38. * f) * (.82 + .34 * r());
            V3 q = p + V3{sign * reach, run, 42. * r.signedUnit()};
            double gain = (.82 + .33 * f) * (1. + .11 * r.signedUnit());
            if (paired) {
                V3 joint = p + (.345 + .22 * r()) * (q - p);
                wood(p, joint, 2.29, 1.98);
                tuft(joint, q, gain);
                continue;
            }
            tuft(p, q, gain);
            for (double t : {.36, .72}) {
                V3 branch = p + (t + .08 * r.signedUnit()) * (q - p);
                V3 out{sign * (12. + 19. * r.signedUnit()), 45. + 14. * r.signedUnit(),
                       27. * r.signedUnit()};
                tuft(branch, branch + out, gain);
            }
        }
    }

    void grow(Species s, int which) {
        if (s == birch) {
            birchShoot(which);
        } else {
            coniferShoot(s, which);
        }
    }
};

// The inclined sections occupy 16 slots per row, 196 for spruce and 44
// for pine. The single sections use half the resolution on each axis.
struct TuftMap {
    static constexpr int width = 2048, spruceHeight = 13 * 32, fullHeight = spruceHeight + 3 * 96;
    static constexpr int farSpruce = fullHeight + 4 * 16, height = farSpruce + 48;
    static constexpr int mips = 3;
    std::vector<uint8_t> pixels;
    int count[4]{};

    TuftMap();
    void reduce(Spray &spray, Species species, Spray &near, Spray &far);
};
} // namespace fly::branches::detail
