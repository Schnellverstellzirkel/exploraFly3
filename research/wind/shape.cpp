#include "contact.hull.hpp"
#include "hinges.hpp"
#include "sweep.hpp"
#include <chrono>
#include <cstdio>

using namespace fly;

namespace {
double distance2(V3 p, V3 a, V3 b, V3 c) {
    auto segment = [](V3 q, V3 r) {
        V3 e = r - q;
        return norm2(q + e * std::clamp(-dot(q, e) / std::max(1.e-20, norm2(e)), 0., 1.));
    };
    a -= p;
    b -= p;
    c -= p;
    V3 n = cross(b - a, c - a);
    if (dot(cross(a, b), n) >= 0 && dot(cross(b, c), n) >= 0 && dot(cross(c, a), n) >= 0) {
        double d = dot(n, a);
        return d * d / norm2(n);
    }
    return std::min({segment(a, b), segment(b, c), segment(c, a)});
}

struct Distance {
    double sum2 = 0., peak = 0.;
    std::vector<double> all;
    V3 where{};

    void add(double d, V3 p) {
        sum2 += d * d;
        all.push_back(std::abs(d));
        if (std::abs(d) > std::abs(peak)) {
            peak = d;
            where = p;
        }
    }

    void show(const char *name) {
        std::sort(all.begin(), all.end());
        auto n = all.size();
        if (!n) {
            return;
        }
        std::printf("  %-10s %6zu · rms %6.2f p95 %6.2f p99 %6.2f peak %+6.2f mm · "
                    "at %+.3f %+.3f %+.3f\n",
                    name, n, 1000 * std::sqrt(sum2 / n), 1000 * all[n * 95 / 100],
                    1000 * all[n * 99 / 100], 1000 * peak, where.x, where.y, where.z);
    }
};

void localCoverage(const wyvern::Model &plane) {
    const auto &h = contact::shell();
    Distance distances[7];
    for (auto &v : plane.vertices) {
        using contact::Part;
        Part part;
        switch (int(v.point.w)) {
        case wyvern::body:
        case wyvern::spinner:
            part = Part::fuselage;
            break;
        case wyvern::glass:
        case wyvern::windscreen:
            part = Part::canopy;
            break;
        case wyvern::wing:
            part = Part::wing;
            break;
        case wyvern::tailplane:
            part = Part::stabilizer;
            break;
        case wyvern::fin:
            part = Part::fin;
            break;
        case wyvern::finlet:
            part = Part::finlet;
            break;
        case wyvern::prop:
            part = Part::propeller;
            break;
        default:
            continue;
        }
        V3 p = v.point.xyz();
        double nearest = 1.e10;
        for (int i = 0; i < h.pieceCount; ++i) {
            auto &piece = h.pieces[i];
            if (part != piece.part) {
                continue;
            }
            auto at = h.vertices.data() + piece.vertexStart;
            for (int j = 0; j < piece.faces; ++j) {
                auto f = h.faces[piece.faceStart + j];
                nearest = std::min(nearest, distance2(p, at[f.a].position(), at[f.b].position(),
                                                      at[f.c].position()));
            }
        }
        distances[int(part)].add(std::sqrt(nearest), p);
    }
    const char *names[]{"fuselage", "canopy", "propeller", "wing", "stabilizer", "fin", "finlet"};
    for (int i = 0; i < 7; ++i) {
        distances[i].show(names[i]);
    }
}

// Test a sector of the swept solid by axial ray casting. Distance to
// the surface alone mislabels an enclosed blade root as a miss.
void sweptPropeller(const wyvern::Model &plane) {
    const auto &h = contact::shell();
    Distance error;
    for (auto &vertex : plane.vertices) {
        if (int(vertex.point.w) != wyvern::prop) {
            continue;
        }
        V3 p = vertex.point.xyz();
        double r = std::hypot(p.x, p.z);
        for (int i = 0; i < h.pieceCount; ++i) {
            auto &piece = h.pieces[i];
            if (piece.part != contact::Part::propeller || std::abs(piece.centre.y - p.y) > .2) {
                continue;
            }
            auto at = h.vertices.data() + piece.vertexStart;
            double worst = 0.;
            for (int k = 0; k < 8; ++k) {
                double angle = 2. * pi * k / (24 * 8);
                V3 q{r * std::sin(angle), p.y, r * std::cos(angle)};
                double lo = 1.e8, hi = -1.e8, nearest = 1.e8;
                for (int j = 0; j < piece.faces; ++j) {
                    auto f = h.faces[piece.faceStart + j];
                    V3 a = at[f.a].position(), b = at[f.b].position(), c = at[f.c].position();
                    double n = cross(b - a, c - a).y;
                    double u = cross(q - a, c - a).y / n, v = cross(b - a, q - a).y / n;
                    if (u >= -1.e-10 && v >= -1.e-10 && u + v <= 1. + 1.e-10) {
                        double y = a.y + u * (b.y - a.y) + v * (c.y - a.y);
                        lo = std::min(lo, y);
                        hi = std::max(hi, y);
                    }
                    nearest = std::min(nearest, distance2(q, a, b, c));
                }
                if (q.y < lo || q.y > hi) {
                    worst = std::max(worst, std::sqrt(nearest));
                }
            }
            error.add(worst, {r, p.y - at[0].y, 0.});
        }
    }
    error.show("prop miss");
}

V3 render(const wyvern::Vertex &v, const Pilot &p) {
    // Renderer hinge motion in Rodrigues form, independent of the contact rotations.
    int id = int(v.param.z);
    V3 point = v.point.xyz();
    if (id < 10 || id > 18) {
        return point;
    }
    double side = id == 10 || id == 12 || id == 15 || id == 17 ? -1. : 1.;
    auto h = id <= 11   ? wyvern::aileron
             : id <= 13 ? wyvern::elevator
             : id == 14 ? wyvern::rudder
             : id <= 16 ? wyvern::brakeUpper
                        : wyvern::brakeLower;
    double roll = p.roll * side;
    double angle = rad(id <= 11   ? -roll * (roll > 0 ? 23. : 16.)
                       : id <= 13 ? -p.pitch * (p.pitch > 0 ? 24. : 19.)
                       : id == 14 ? 28. * p.yaw
                       : id <= 16 ? -97. * p.brake
                                  : 63. * p.brake);
    V3 pivot = id == 14 ? V3{0, h.y, h.start} : V3{side * h.start, h.y, h.z};
    V3 axis = unit(id == 14 ? V3{0, h.sweep, 1} : V3{1., side * h.sweep, side * h.rise});
    double c = std::cos(angle), s = std::sin(angle);
    V3 q = point - pivot;
    return pivot + q * c + cross(axis, q) * s + axis * ((1. - c) * dot(axis, q));
}

void wingCoverage(const wyvern::Model &plane, Pilot control, double boost) {
    const auto &h = contact::shell();
    std::vector<V3> shell;
    for (int i = 0; i < h.pieceCount; ++i) {
        auto &piece = h.pieces[i];
        contact::Hinge hinge(piece.joint);
        double angle = hinge.angle(control);
        for (int j = 0; j < piece.count; ++j) {
            V3 v = h.vertices[piece.vertexStart + j].position();
            shell.push_back(wyvern::sweptPoint(hinge.apply(v, angle), boost, piece.joint));
        }
    }
    Distance distances[2];
    for (const auto &v : plane.vertices) {
        if (int(v.point.w) != wyvern::wing || std::abs(v.point.x) < 2.7 ||
            v.point.y <= wyvern::sweepCutoff) {
            continue;
        }
        V3 p = wyvern::sweptPoint(render(v, control), boost, int(v.param.z));
        double nearest = 1.e6;
        for (int i = 0; i < h.pieceCount; ++i) {
            auto &piece = h.pieces[i];
            if (piece.part != contact::Part::wing || piece.centre.x * p.x < 0.) {
                continue;
            }
            auto at = shell.data() + piece.vertexStart;
            for (int j = 0; j < piece.faces; ++j) {
                auto f = h.faces[piece.faceStart + j];
                nearest = std::min(nearest, distance2(p, at[f.a], at[f.b], at[f.c]));
            }
        }
        distances[std::abs(v.point.x) > wyvern::sweepEnd].add(std::sqrt(nearest), p);
    }
    std::printf("Boost %.1f brake %.1f\n", boost, control.brake);
    distances[0].show("transition");
    distances[1].show("outer");
}

void support(const wyvern::Model &plane, Pilot control, int count, double boost = 0.) {
    std::printf("Boost %.1f · ", boost);
    const auto &h = contact::shell();
    std::vector<V3> body, blades, model;
    for (int i = 0; i < h.pieceCount; ++i) {
        auto &piece = h.pieces[i];
        contact::Hinge hinge(piece.joint);
        double angle = hinge.angle(control);
        for (int j = 0; j < piece.count; ++j) {
            V3 v = h.vertices[piece.vertexStart + j].position();
            body.push_back(wyvern::sweptPoint(hinge.apply(v, angle), boost, piece.joint));
        }
    }
    for (auto &p : plane.vertices) {
        if (int(p.point.w) == wyvern::prop) {
            blades.push_back({std::hypot(p.point.x, p.point.z), p.point.y, 0});
        } else {
            model.push_back(wyvern::sweptPoint(render(p, control), boost, int(p.param.z)));
        }
    }
    Distance error;
    double maxMiss = 0., maxPadding = 0.;
    V3 miss{};
    for (int j = 0; j < count + 6; ++j) {
        double z = 2. * (j + .5) / count - 1, r = std::sqrt(std::max(0., 1 - z * z));
        double phi = 2.399963229728653 * j;
        constexpr V3 axes[]{east, -east, north, -north, zenith, -zenith};
        V3 n = j < count ? V3{r * std::cos(phi), r * std::sin(phi), z} : axes[j - count];
        double estimate = -1.e6, reference = -1.e6;
        for (auto p : body) {
            estimate = std::max(estimate, dot(n, p));
        }
        for (auto p : model) {
            reference = std::max(reference, dot(n, p));
        }
        double radial = std::hypot(n.x, n.z);
        for (auto p : blades) {
            reference = std::max(reference, radial * p.x + n.y * p.y);
        }
        error.add(estimate - reference, n);
        if (reference - estimate > maxMiss) {
            maxMiss = reference - estimate;
            miss = n;
        }
        maxPadding = std::max(maxPadding, estimate - reference);
    }
    error.show("planes");
    auto nearest = [&](std::vector<V3> &points) {
        return *std::max_element(points.begin(), points.end(),
                                 [&](V3 a, V3 b) { return dot(miss, a) < dot(miss, b); });
    };
    V3 skin = nearest(model), shell = nearest(body);
    std::printf("  Max early %+.3f mm, late %+.3f mm at (%+.4f, %+.4f, %+.4f) · "
                "skin [%+.3f %+.3f %+.3f], contact [%+.3f %+.3f %+.3f]\n",
                maxPadding * 1000, maxMiss * 1000, miss.x, miss.y, miss.z, skin.x, skin.y, skin.z,
                shell.x, shell.y, shell.z);
}
} // namespace

int main(int argc, char **) {
    const auto &h = contact::shell();
    std::printf("Shell · %d pieces · %d vertices · %d faces · %zu bytes\n", h.pieceCount,
                h.vertexCount, h.faceCount, sizeof(h));
    if (argc > 1) {
        std::array<double, 256> us{};
        int sum = 0;
        for (auto &t : us) {
            auto start = std::chrono::steady_clock::now();
            contact::Hull cold;
            auto finish = std::chrono::steady_clock::now();
            sum += cold.faceCount;
            t = std::chrono::duration<double>(finish - start).count() * 1.e6;
        }
        std::sort(us.begin(), us.end());
        std::printf("Construction μs · median %.2f p95 %.2f p99 %.2f · check %d\n", us[128],
                    us[243], us[253], sum);
    }
    auto plane = wyvern::build();
    std::printf("Visual model · %zu vertices · %zu faces\n", plane.vertices.size(),
                plane.indices.size() / 3);
    for (double boost : {0., 1.}) {
        wingCoverage(plane, {}, boost);
        wingCoverage(plane, {1., 1., 1., 0., 1.}, boost);
    }
    localCoverage(plane);
    sweptPropeller(plane);
    int count = argc > 1 ? 2048 : 512;
    support(plane, {}, count);
    support(plane, {1., 1., 1., 0., 1.}, count);
    support(plane, {-1., -1., -1., 0., 1.}, count);
    support(plane, {}, count, 1.);
    support(plane, {1., 1., 1., 0., 1.}, count, 1.);
    support(plane, {-1., -1., -1., 0., 1.}, count, 1.);
}
