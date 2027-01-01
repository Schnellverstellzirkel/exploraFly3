#include "lanes_bridge.hpp"
#include "lanes_profiles.hpp"
#include "erosion.hpp"
#include "patches.hpp"
#include "villages_footing.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <span>

namespace fly::lanes {
namespace {
using village::Structure;
using village::Surface;

using profile::Span;

struct Finish {
    Surface surface;
    V3 rgb;
};

constexpr Finish pavement{Surface::asphalt, {.112, .111, .106}},
    concrete{Surface::concrete, {.226, .216, .194}}, footing{Surface::concrete, {.144, .141, .129}},
    girder{Surface::steel, {.084, .109, .114}}, rail{Surface::steel, {.265, .279, .272}},
    gravel{Surface::concrete, {.181, .165, .132}}, bank{Surface::concrete, {.084, .095, .047}},
    worn{Surface::asphalt, {.099, .098, .096}}, edge{Surface::asphalt, {.49, .49, .47}},
    fill{Surface::concrete, {.047, .042, .022}}, zinc{Surface::steel, {.165, .178, .172}},
    grit{Surface::concrete, {.135, .122, .102}};

struct Bridge {
    const Span &record;
    const Terrain &terrain;
    Structure &mesh;
    bool shortSpan;

    bool slab() const { return shortSpan && !record.steel; }

    // The survey resolves channels below these decks, but short spans
    // can fall between coarse DEM nodes. Preserve the measured gradient
    // and lift only enough to clear the road at each terrain resolution.
    void clearDeck() {
        double half = .5 * record.metres, w = .5 * record.width;
        village::GroundPatch patch(terrain, nullptr, mesh.origin, std::hypot(half, w));
        V3 u = record.axis, v = cross(zenith, u);
        int n = int(std::ceil(record.metres));
        for (int i = 0; i < n; ++i) {
            double a = 2. * i / n - 1., b = 2. * (i + 1) / n - 1.;
            V3 centre = u * (.5 * half * (a + b));
            double high = patch.bounds(centre, u, v, half / n, w - .25).high;
            double low = std::min(record.profile(a), record.profile(b));
            mesh.origin.z = std::max(mesh.origin.z, high + .05 - low);
        }
    }


    double thickness() const {
        // Estimate the solid plate at one sixteenth of the span, plus asphalt.
        return slab() ? .05 + record.longest / 16. : .87;
    }

    V3 transform(V3 p) const {
        return record.axis * p.x + cross(zenith, record.axis) * p.y + zenith * p.z;
    }

    double ground(double x, double y) const {
        auto q = mesh.origin + transform({x, y, 0.});
        return erosion::ground(terrain, q.x, q.y, {}, double(patchSide) / patchCells).height -
               mesh.origin.z;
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
        double top = record.profile(x * 2. / record.metres) - thickness();
        double w = record.width * (abutment ? 1.06 : .86);
        double low = std::min({ground(x, 0), ground(x, -.5 * w), ground(x, .5 * w), top}) - 2.;
        double depth = abutment ? 1.4 : .83;
        column(x, 0, depth, w, low, top - .24, footing, .72);
        column(x, 0, depth + .23, w + .17, top - .24, top, concrete, .52);
    }

    // Continue the existing 100 mm dashed edge lines over raised approaches.
    // Split the surface on the paint boundaries to avoid coplanar overlays.
    void marked(int side, V3 a, V3 b, V3 c, V3 d) {
        double arc = std::abs(a.x) - .5 * record.metres + record.dash[side > 0];
        double length = std::abs(b.x - a.x);
        auto section = [&](double s) {
            V3 l = a + (b - a) * (s / length), r = d + (c - d) * (s / length);
            V3 u = (r - l) / std::hypot(r.x - l.x, r.y - l.y);
            return std::array{l, l + u * .2, l + u * .3, r - u * .3, r - u * .2, r};
        };
        auto from = section(0.);
        for (double s = 0.; s < length;) {
            int k = int(std::floor((arc + s + 1.e-6) / 3.));
            s = std::min(length, (k + 1) * 3. - arc);
            auto to = section(s);
            for (int j = 0; j < 5; j++) {
                Finish mat = (k % 2 == 0 && j % 2 == 1) ? edge : worn;
                if (side > 0) {
                    face(from[j], to[j], to[j + 1], from[j + 1], mat, .96);
                } else {
                    face(to[j], from[j], from[j + 1], to[j + 1], mat, .96);
                }
            }
            from = to;
        }
    }

    // Beyond each abutment the measured profile meets the coarser ground.
    // The last rings sink into the bank or meet the next crossing.
    void approach(int side) {
        using Ring = std::array<V3, 6>;
        auto joint = record.joins[side > 0];
        double reach = shortSpan ? std::min(14., 2. * record.spacing) : 20.;
        if (joint.reach > 0.) {
            reach = joint.reach;
        }
        auto ring = [&](double s) {
            auto [offset, width] = record.section(side, s);
            double t = s / reach;
            double yaw = t * joint.yaw;
            if (joint.reach > 0.) {
                offset = t * joint.offset;
                width = std::lerp(record.width - .84, joint.width, t * t * (3. - 2. * t));
            } else if (shortSpan && s < record.spacing) {
                // Reach full pavement width before the lane end underneath.
                double blend = std::min(1., s / std::min(5.2, record.spacing));
                width = std::lerp(record.width - .84, record.section(side, record.spacing).width,
                                  blend * blend * (3. - 2. * blend));
            }
            Ring result;
            for (int i = 0; i < 6; i++) {
                double d = .5 * width + std::array{1.95, .42, 0., 0., .42, 1.95}[i];
                d = i >= 3 ? d : -d;
                double x = side * (.5 * record.metres + s) - d * std::sin(yaw);
                double y = offset + d * std::cos(yaw);
                double h = ground(x, y);
                double top = joint.reach > 0.
                                 ? std::lerp(record.profile(side), joint.height - mesh.origin.z, t)
                                 : record.top(side, s, h, reach);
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
        Finish slope = shortSpan ? fill : bank;
        Finish shoulder = shortSpan ? grit : gravel;
        constexpr double shortStations[]{1.3, 2.6, 3.9, 5.2, 8., 11., 14.};
        for (int i = 0; i < (shortSpan ? int(std::size(shortStations)) : 5); i++) {
            auto b = ring(shortSpan ? shortStations[i] * (reach / 14.) : 4. * (i + 1));
            for (int k = 0; k < 5; k++) {
                if (k == 2 && record.dash[side > 0] >= 0.) {
                    marked(side, a[k], b[k], b[k + 1], a[k + 1]);
                    continue;
                }
                Finish mat = std::array{slope, shoulder, pavement, shoulder, slope}[k];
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
        if (shortSpan) {
            clearDeck();
        }
        double half = .5 * record.metres, w = record.width;
        // The mean of a quadratic longitudinal deck over [-1,1] contributes
        // one third of its curve term. Approximate shadowing by one slab.
        mesh.deck = {{0., 0., record.curve / 3. - .5 * thickness()},
                     std::atan2(record.axis.y, record.axis.x),
                     half,
                     .5 * w,
                     thickness()};
        bool triple = record.metres > 2. * record.longest;
        int stations = triple ? 6 : 2;
        mesh.vertices.reserve(triple ? 3300 : (shortSpan ? 1850 : 1750));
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
            double plate = slab() ? thickness() : .24;
            run(0, -plate, w, plate - .05, concrete, .89);
            run(0, -.05, w - .84, .05, shortSpan ? worn : pavement, .97);
            for (double sign : {-1., 1.}) {
                run(sign * (.5 * w - .21), -.05, .42, .18, concrete, .92);
                run(sign * (.5 * w - .19), .54, .12, .17, shortSpan ? zinc : rail, .89);
                run(sign * (.5 * w - .23), .99, .09, .085, shortSpan ? zinc : rail, .96);
            }
            int girders = slab() ? 0 : (record.steel ? 2 : 4);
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
                column(t * half, sign * (.5 * w - .23), .097, .095, z + .115, z + 1.,
                       shortSpan ? zinc : rail, .89);
            }
        }
        for (int sign : {-1, 1}) {
            if (triple) {
                support(sign * .5 * record.longest, false);
            }
            support(sign * (slab() ? .5 * record.longest : half - .48), true);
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
    auto append = [&](std::span<const Span> spans, bool shortSpan) {
        for (int y = 0; y < field.height / gridSide; y++) {
            for (int x = 0; x < field.width / gridSide; x++) {
                if (field.regions.at(x, y) != Region::olden) {
                    continue;
                }
                for (auto &span : spans) {
                    auto &mesh = result.emplace_back();
                    mesh.origin = span.centre + V3{field.origin.x + (x + .5) * regionWidth,
                                                   field.origin.y + (y + .5) * regionWidth, 0.};
                    Bridge{span, field, mesh, shortSpan}.generate();
                }
            }
        }
    };
    // Guardrail joins index all surveyed beam spans in tile order.
    append(profile::spans, false);
    append(profile::crossings, true);
    return result;
}
} // namespace fly::lanes
