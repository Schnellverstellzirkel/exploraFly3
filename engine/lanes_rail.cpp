#include "lanes_bridge.hpp"
#include "lanes_profiles.hpp"
#include "erosion.hpp"
#include "patches.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace fly::lanes {
namespace {
using village::Structure;
using village::Surface;

enum class Barrier : uint8_t { timber, steel, sigma, concrete };

struct Station {
    int16_t east, north; // 1/16 m around the 1 m survey's centre
    int8_t nx, ny;       // outward from the carriageway
    uint8_t gap, radius, returnHeight;

    V3 point() const { return {4848. + east / 16., 3048. + north / 16., 0.}; }
};

struct Run {
    uint16_t first, last;
    Barrier type;
};

struct Join {
    uint16_t station;
    uint8_t bridge;
    int8_t end, side;
};

#include "lanes_rail.inc"

struct Finish {
    Surface surface;
    V3 rgb;
    double ao;
};

constexpr Finish zinc{Surface::steel, {.251, .262, .256}, .94},
    web{Surface::steel, {.163, .176, .175}, .80}, iron{Surface::steel, {.133, .142, .138}, .79},
    timber{Surface::wood, {.135, .098, .064}, .85},
    cement{Surface::concrete, {.195, .191, .177}, .91};

struct Joint {
    V3 p, axis;
    double level, rise;

    V3 at(double lateral, double z) const { return p + axis * lateral + zenith * (level + z); }
};

struct Builder {
    Structure &mesh;
    const Terrain &field;
    Point tile;

    double ground(V3 p) const {
        auto q = mesh.origin + p;
        return erosion::ground(field, q.x, q.y, {}, double(patchSide) / patchCells).height -
               mesh.origin.z;
    }

    void face(V3 a, V3 b, V3 c, V3 d, V3 expected, Finish f) {
        V3 n = unit(cross(b - a, c - a));
        if (dot(n, expected) < 0.) {
            std::swap(a, c);
            n = -n;
        }
        auto push = [&](V3 p, V3 normal) {
            mesh.vertices.push_back({p, normal, f.rgb, f.surface, f.ao});
        };
        auto tri = [&](unsigned i) {
            for (unsigned j = 0; j < 3; j++) {
                mesh.indices.push_back(uint16_t(i + j));
            }
        };
        unsigned first = unsigned(mesh.vertices.size());
        push(a, n);
        push(b, n);
        push(c, n);
        tri(first);
        V3 m = unit(cross(c - a, d - a));
        if (dot(n, m) > .999999) {
            push(d, n);
            mesh.indices.insert(mesh.indices.end(),
                                {uint16_t(first), uint16_t(first + 2), uint16_t(first + 3)});
        } else {
            push(a, m);
            push(c, m);
            push(d, m);
            tri(first + 3);
        }
    }

    Joint joint(unsigned index) const {
        auto s = stations[index];
        V3 p = tile + s.point() - mesh.origin;
        p.z = 0.;
        auto n = unit(V3{double(s.nx), double(s.ny)});
        double z = ground(p);
        double h = ground(p - n * (s.gap / 128.));
        // Rail height follows the adjacent shoulder. On sloping banks the
        // toe of each post independently tracks the visible terrain.
        double base = std::max(z, std::min(h, z + .38));
        return {p, n, base, s.returnHeight / 255.};
    }

    void post(const Joint &a, Barrier type) {
        if (a.rise < .20) {
            return;
        }
        bool wood = type == Barrier::timber;
        double w = wood ? .071 : .053;
        V3 dx = cross(a.axis, zenith) * w, dy = a.axis * w;
        V3 top = a.at(w + .011, .709 - (1. - a.rise) * .865);
        double toe = ground(top) - .42;
        if (top.z <= toe + .08) {
            return;
        }
        V3 drop = zenith * (toe - top.z);
        auto f = wood ? timber : iron;
        auto edge = [&](V3 x, V3 y) {
            V3 u = top + x + y, v = top + x - y;
            face(u, v, v + drop, u + drop, x, f);
        };
        edge(dx, dy);
        edge(-dx, dy);
        edge(dy, dx);
        edge(-dy, dx);
        face(top + dx + dy, top - dx + dy, top - dx - dy, top + dx - dy, zenith, f);
    }

    // Sweep a closed corrugated steel section. The rearmost edge sits
    // against the post. Each facet retains its own lighting normal.
    void beam(const Joint &a, const Joint &b, bool first, bool last) {
        constexpr std::array<double, 7> y{-.052, -.084, -.014, -.084, -.052, .012, .012};
        constexpr std::array<double, 7> z{.440, .514, .595, .677, .750, .750, .440};
        auto at = [&](const Joint &q, unsigned i) {
            return q.at(y[i], z[i] - (1. - q.rise) * .865);
        };
        auto axis = (a.axis + b.axis) * .5;
        auto d = b.p - a.p;
        for (unsigned i = 0; i < 7; i++) {
            unsigned j = (i + 1) % 7;
            V3 normal = axis * (z[i] - z[j]) + zenith * (y[j] - y[i]);
            face(at(a, i), at(a, j), at(b, j), at(b, i), normal, i >= 5 ? web : zinc);
        }
        // Closing the inside of a folded profile takes three short quads.
        auto end = [&](const Joint &q, V3 normal) {
            V3 mid = q.at(.012, z[2] - (1. - q.rise) * .865);
            face(at(q, 6), at(q, 0), at(q, 1), mid, normal, web);
            face(mid, at(q, 1), at(q, 2), at(q, 3), normal, web);
            face(mid, at(q, 3), at(q, 4), at(q, 5), normal, web);
        };
        if (first) {
            end(a, -d);
        }
        if (last) {
            end(b, d);
        }
    }

    void wall(const Joint &a, const Joint &b, bool first, bool last) {
        auto ring = [&](const Joint &q) {
            return std::array<V3, 4>{q.at(-.115, -1.23), q.at(-.065, .66), q.at(.156, .66),
                                     q.at(.22, -1.23)};
        };
        auto p = ring(a), q = ring(b);
        V3 n = unit(a.axis + b.axis), d = b.p - a.p;
        face(p[0], p[1], q[1], q[0], -n, cement);
        face(p[1], p[2], q[2], q[1], zenith, cement);
        face(p[2], p[3], q[3], q[2], n, cement);
        if (first) {
            face(p[0], p[1], p[2], p[3], -d, cement);
        }
        if (last) {
            face(q[0], q[1], q[2], q[3], d, cement);
        }
    }

    // Continue an observed barrier to its matching bridge parapet. The
    // innermost 20 m follow the same surveyed offset, width and road height
    // as the abutment fill. Further out, meet the field rail at its first
    // complete station, including that station's actual shoulder height.
    void continuation(Join link, Barrier type) {
        const auto &span = profile::spans[link.bridge];
        auto out = joint(link.station);
        V3 t = span.axis * link.end, n = cross(zenith, span.axis) * link.side;
        double half = .5 * span.metres;
        double distance = dot(out.p, t) - half;
        auto at = [&](double s) {
            auto [offset, width] = span.section(link.end, s);
            return offset * link.side + .5 * width + std::lerp(.21, .32, std::min(s * .1, 1.));
        };
        double gap = dot(n, out.p) - at(distance);
        auto section = [&](double s) {
            double f = std::max(0., 1. - (distance - s) / std::max(8., distance - 16.));
            f = f * f * (3. - 2. * f);
            V3 p = t * (half + s) + n * (at(s) + gap * f);
            V3 axis = unit(n + (out.axis - n) * f);
            double z = ground(p);
            double base = std::max(z, span.top(link.end, s, z));
            return Joint{p, axis, base, 1.};
        };
        int pieces = int(std::ceil(distance / (type == Barrier::timber ? 4. : 2.)));
        Joint a = section(0.);
        for (int i = 1; i <= pieces; i++) {
            Joint b = i == pieces ? out : section(i * distance / pieces);
            if (type == Barrier::concrete) {
                wall(a, b, i == 1, false);
            } else {
                if (i < pieces) {
                    post(b, type);
                }
                beam(a, b, i == 1, false);
            }
            a = b;
        }
    }

    void piece(Run run, unsigned first, unsigned last) {
        auto centre = tile + (stations[first].point() + stations[last].point()) * .5;
        centre.z = field.elevation(centre.x, centre.y);
        mesh.origin = centre;
        mesh.maxPixelMetres = .78f;
        bool cast = run.type == Barrier::concrete;
        mesh.vertices.reserve((last - first + 1) * (cast ? 18 : 62));
        mesh.indices.reserve((last - first + 1) * (cast ? 18 : 72));
        auto a = joint(first);
        if (first == run.first && !cast) {
            post(a, run.type);
        }
        for (unsigned k = first + 1; k <= last; k++) {
            auto b = joint(k);
            if (cast) {
                wall(a, b, k == run.first + 1u, k == run.last);
            } else {
                post(b, run.type);
                beam(a, b, k == run.first + 1u, k == run.last);
            }
            a = b;
        }
    }
};
} // namespace

std::vector<village::Structure> structures(const Terrain &field) {
    auto result = bridges(field);
    if (result.empty()) {
        return result;
    }
    size_t base = 0;
    for (int y = 0; y < field.height / gridSide; y++) {
        for (int x = 0; x < field.width / gridSide; x++) {
            if (field.regions.at(x, y) != Region::olden) {
                continue;
            }
            Point tile = field.origin + V3{(x + .5) * regionWidth, (y + .5) * regionWidth, 0.};
            for (auto splice : joins) {
                for (auto run : runs) {
                    if (splice.station != run.first && splice.station != run.last) {
                        continue;
                    }
                    Builder{result[base + splice.bridge], field, tile}.continuation(splice,
                                                                                    run.type);
                    break;
                }
            }
            base += std::size(profile::spans);
            for (auto run : runs) {
                for (unsigned i = run.first; i < run.last;) {
                    unsigned j = i + 1;
                    double arc = 0.;
                    while (j < run.last) {
                        arc += length(stations[j].point() - stations[j - 1].point());
                        if (arc > 88.) {
                            break;
                        }
                        ++j;
                    }
                    Builder{result.emplace_back(), field, tile}.piece(run, i, j);
                    i = j;
                }
            }
        }
    }
    return result;
}
} // namespace fly::lanes
