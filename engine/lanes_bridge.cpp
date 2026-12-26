#include "lanes_bridge.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace fly::lanes {
namespace {
using village::Structure;
using village::Surface;

struct Approach {
    double offset, width;
};

struct Span {
    Point centre;
    V3 axis;
    double grade, curve, metres, longest, width;
    bool steel;
    Approach links[4]; // at 10 and 20 m beyond each abutment

    double profile(double t) const { return (curve * t + grade) * t; }
};

constexpr Span spans[] = {
#include "lanes_spans.inc"
};

struct Finish {
    Surface surface;
    V3 rgb;
};

constexpr Finish pavement{Surface::asphalt, {.112, .111, .106}},
    concrete{Surface::concrete, {.226, .216, .194}}, footing{Surface::concrete, {.144, .141, .129}},
    girder{Surface::steel, {.084, .109, .114}}, rail{Surface::steel, {.265, .279, .272}},
    gravel{Surface::concrete, {.181, .165, .132}}, bank{Surface::concrete, {.084, .095, .047}};

struct Bridge {
    const Span &record;
    const Terrain &terrain;
    Structure &mesh;

    V3 transform(V3 p) const {
        return record.axis * p.x + cross(zenith, record.axis) * p.y + zenith * p.z;
    }

    double ground(double x, double y) const {
        auto q = mesh.origin + transform({x, y, 0.});
        return terrain.elevation(q.x, q.y) - mesh.origin.z;
    }

    void face(V3 a, V3 b, V3 c, V3 d, Finish material, double ao) {
        auto vertex = [&](V3 p, V3 n) {
            mesh.vertices.push_back(
                {transform(p), transform(n), material.rgb, material.surface, ao});
        };
        auto index = [&](uint16_t i) {
            for (unsigned k : {0u, 1u, 2u}) {
                mesh.indices.push_back(uint16_t(i + k));
            }
        };
        auto first = uint16_t(mesh.vertices.size());
        V3 n = unit(cross(b - a, c - a));
        vertex(a, n);
        vertex(b, n);
        vertex(c, n);
        index(first);
        if (std::abs(dot(n, d - a)) < 1.e-6) {
            vertex(d, n);
            mesh.indices.insert(mesh.indices.end(),
                                {first, uint16_t(first + 2), uint16_t(first + 3)});
        } else {
            // The approaches blend into a cross slope. Split the diagonals
            // there so each triangle keeps its actual geometric normal.
            n = unit(cross(c - a, d - a));
            vertex(a, n);
            vertex(c, n);
            vertex(d, n);
            index(first + 3);
        }
    }

    // Sweep a closed rectangular cross-section between two deck stations.
    void beam(V3 a, V3 b, double w, double h, Finish material, double ao, bool start, bool end) {
        V3 y = north * (.5 * w), z = zenith * h;
        face(a - y, a + y, b + y, b - y, material, .49 * ao);
        face(a + y, a + y + z, b + y + z, b + y, material, ao);
        face(a + y + z, a - y + z, b - y + z, b + y + z, material, ao);
        face(a - y + z, a - y, b - y, b - y + z, material, ao);
        if (start) {
            face(a - y, a - y + z, a + y + z, a + y, material, ao);
        }
        if (end) {
            face(b - y, b + y, b + y + z, b - y + z, material, ao);
        }
    }

    void column(double x, double y, double sx, double sy, double low, double high, Finish material,
                double ao) {
        V3 a{x - .5 * sx, y - .5 * sy, low}, b = a + east * sx, c = b + north * sy,
                                             d = a + north * sy;
        V3 z = zenith * (high - low);
        face(a, b, b + z, a + z, material, ao);
        face(b, c, c + z, b + z, material, ao);
        face(c, d, d + z, c + z, material, ao);
        face(d, a, a + z, d + z, material, ao);
        face(a + z, b + z, c + z, d + z, material, ao);
    }

    void support(double x, bool abutment) {
        double top = record.profile(x * 2. / record.metres) - .87;
        double w = record.width * (abutment ? 1.06 : .86);
        double low = std::min({ground(x, 0), ground(x, -.5 * w), ground(x, .5 * w), top}) - 2.;
        double depth = abutment ? 1.4 : .83;
        column(x, 0, depth, w, low, top - .24, footing, .72);
        column(x, 0, depth + .23, w + .17, top - .24, top, concrete, .52);
    }

    // Beyond each abutment the measured profile meets the coarser ground.
    // The last rings intersect the terrain across the whole road width.
    void approach(int side) {
        using Ring = std::array<V3, 6>;
        auto ring = [&](double s) {
            auto links = &record.links[side > 0 ? 2 : 0];
            double t = s / 20., u = 2. * t;
            double offset =
                links[0].offset * u + (links[1].offset - 2. * links[0].offset) * .5 * u * (u - 1.);
            double width = u < 1. ? std::lerp(record.width - .84, links[0].width, u)
                                  : std::lerp(links[0].width, links[1].width, u - 1.);
            double x = side * (.5 * record.metres + s);
            double z = record.profile(side);
            double blend = t * t * (3. - 2. * t);
            Ring result;
            for (int i = 0; i < 6; i++) {
                double d = .5 * width + std::array{1.95, .42, 0., 0., .42, 1.95}[i];
                double y = offset + (i >= 3 ? d : -d);
                double h = ground(x, y);
                double top = std::lerp(z, h - .24, blend);
                if (i == 0 || i == 5) {
                    top = std::min(top - 1.6, h - 1.35);
                }
                if (i == 1 || i == 4) {
                    top -= .045;
                }
                result[i] = {x, y, top};
            }
            return result;
        };
        auto a = ring(0.);
        // Close the fill at the back of the abutment, below the kerbs
        // and between the girders. Continue directly into the bank.
        auto wall = [&](V3 left, V3 right) {
            double bottom = std::min(a[0].z, a[5].z) - .1;
            V3 l{left.x, left.y, bottom}, r{right.x, right.y, bottom};
            if (side > 0) {
                face(l, left, right, r, footing, .58);
            } else {
                face(r, right, left, l, footing, .58);
            }
        };
        wall(a[0], a[1]);
        wall(a[1] - zenith * .195, a[4] - zenith * .195);
        wall(a[4], a[5]);
        for (int i = 1; i <= 5; i++) {
            auto b = ring(4. * i);
            for (int k = 0; k < 5; k++) {
                Finish mat = std::array{bank, gravel, pavement, gravel, bank}[k];
                if (side > 0) {
                    face(a[k], b[k], b[k + 1], a[k + 1], mat, .96);
                } else {
                    face(b[k], a[k], a[k + 1], b[k + 1], mat, .96);
                }
            }
            a = b;
        }
    }

    void generate() {
        double half = .5 * record.metres, w = record.width;
        // The mean of a quadratic longitudinal deck over [-1,1] contributes
        // one third of its curve term. Approximate shadowing by one slab.
        mesh.deck = {{0., 0., record.curve / 3. - .435},
                     std::atan2(record.axis.y, record.axis.x),
                     half,
                     .5 * w,
                     .87};
        bool triple = record.metres > 2. * record.longest;
        int stations = triple ? 6 : 2;
        mesh.vertices.reserve(triple ? 3300 : 1750);
        mesh.indices.reserve(triple ? 4600 : 2450);
        auto at = [&](double t, double y, double rise) {
            return V3{half * t, y, record.profile(t) + rise};
        };
        for (int i = 0; i < stations; i++) {
            double a = 2. * i / stations - 1., b = 2. * (i + 1) / stations - 1.;
            bool first = i == 0, last = i + 1 == stations;
            auto run = [&](double y, double z, double width, double height, Finish mat, double ao) {
                beam(at(a, y, z), at(b, y, z), width, height, mat, ao, first, last);
            };
            run(0, -.24, w, .19, concrete, .89);
            run(0, -.05, w - .84, .05, pavement, .97);
            for (double sign : {-1., 1.}) {
                run(sign * (.5 * w - .21), -.05, .42, .18, concrete, .92);
                run(sign * (.5 * w - .19), .54, .12, .17, rail, .89);
                run(sign * (.5 * w - .23), .99, .09, .085, rail, .96);
            }
            int girders = record.steel ? 2 : 4;
            for (int j = 0; j < girders; j++) {
                double y = w * .32 * (2. * j / (girders - 1) - 1.);
                if (record.steel) {
                    run(y, -.81, .08, .57, girder, .56);
                    run(y, -.87, .31, .06, girder, .74);
                } else {
                    run(y, -.87, .43, .63, concrete, .58);
                }
            }
        }
        // Posts follow the polygonal deck, including its joints.
        int posts = int(std::ceil((record.metres - .38) / 2.));
        for (int i = 0; i <= posts; i++) {
            double t = (2. * i / posts - 1.) * (1. - .19 / half);
            double k = (t + 1.) * .5 * stations;
            double u = 2. * std::floor(k) / stations - 1.;
            double z =
                std::lerp(record.profile(u), record.profile(u + 2. / stations), k - std::floor(k));
            for (double sign : {-1., 1.}) {
                column(t * half, sign * (.5 * w - .23), .097, .095, z + .115, z + 1., rail, .89);
            }
        }
        for (int sign : {-1, 1}) {
            if (triple) {
                support(sign * .5 * record.longest, false);
            }
            support(sign * (half - .48), true);
            approach(sign);
        }
    }
};
} // namespace

std::vector<village::Structure> bridges(const Terrain &field) {
    std::vector<village::Structure> result;
    if (!field.surveyPath.empty()) {
        return result;
    }
    for (int y = 0; y < field.height / gridSide; y++) {
        for (int x = 0; x < field.width / gridSide; x++) {
            if (field.regions.at(x, y) != Region::olden) {
                continue;
            }
            for (auto &span : spans) {
                auto &mesh = result.emplace_back();
                mesh.origin = span.centre + V3{field.origin.x + (x + .5) * regionWidth,
                                               field.origin.y + (y + .5) * regionWidth, 0.};
                Bridge{span, field, mesh}.generate();
            }
        }
    }
    return result;
}
} // namespace fly::lanes
