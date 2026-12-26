#include "eyewear.hpp"
#include "../aircraftlight/oracle.hpp"
#include <cstdio>

namespace {
double edgeDist2(V3 p, V3 a, V3 b) {
    V3 d = b - a;
    return norm2(p - a - d * std::clamp(dot(p - a, d) / norm2(d), 0., 1.));
}

double distance2(V3 p, const CpuTriangle &t) {
    if (dot(t.n, cross(t.b - t.a, p - t.a)) >= 0. && dot(t.n, cross(t.c - t.b, p - t.b)) >= 0. &&
        dot(t.n, cross(t.a - t.c, p - t.c)) >= 0.) {
        double h = dot(t.n, p - t.a);
        return h * h / norm2(t.n);
    }
    return std::min({edgeDist2(p, t.a, t.b), edgeDist2(p, t.b, t.c), edgeDist2(p, t.c, t.a)});
}

struct Nearest {
    double squared = 1.;
    uint32_t first = 0;
};

double lower2(V3 p, const CpuNode &n) {
    V3 q = {std::clamp(p.x, n.lo.x, n.hi.x), std::clamp(p.y, n.lo.y, n.hi.y),
            std::clamp(p.z, n.lo.z, n.hi.z)};
    return norm2(p - q);
}

void nearest(V3 p, const CpuTree &tree, Nearest &r, uint32_t i = 0) {
    const auto &n = tree.nodes[i];
    if (!n.left) {
        for (unsigned j = n.begin; j < n.end; ++j) {
            double q = distance2(p, tree.faces[j]);
            if (q < r.squared) {
                r = {q, tree.faces[j].first};
            }
        }
        return;
    }
    unsigned a = n.left, b = n.right;
    double x = lower2(p, tree.nodes[a]), y = lower2(p, tree.nodes[b]);
    if (x > y) {
        std::swap(a, b);
        std::swap(x, y);
    }
    if (x < r.squared) {
        nearest(p, tree, r, a);
    }
    if (y < r.squared) {
        nearest(p, tree, r, b);
    }
}

struct Counter {
    int count = 0, nominal = 0, wide = 0;
    double smallest = 1.;
    int yaw = 0, tilt = 0, mat = -1, detail = -1;

    void add(const Model &m, Nearest r, int pan, int elev) {
        double mm = std::sqrt(r.squared);
        ++count;
        if (mm < smallest) {
            smallest = mm;
            yaw = pan;
            tilt = elev;
            const auto &v = m.vertices[m.indices[r.first]];
            mat = int(v.point.w);
            detail = int(v.param.w);
        }
        nominal += mm < .035 * std::sqrt(1. + std::pow(std::tan(rad(34)), 2) * (1. + 81. / 256.));
        wide += mm < .035 * std::sqrt(1. + std::pow(std::tan(rad(62)), 2) * (1. + 81. / 256.));
    }

    void report(int limit) const {
        printf("%d,%d,%.3f,%d,%d,%d,%d,%d,%d\n", limit, count, 1000. * smallest, yaw, tilt, mat,
               detail, nominal, wide);
    }
};
} // namespace

int main(int argc, char **argv) {
    Model shell = build();
    shell.indices.erase(shell.indices.begin() + shell.hull, shell.indices.begin() + shell.pilot);
    shell.inside = shell.indices.size();
    CpuTree t(shell);
    bool production = argc == 1;
    AirView viewer{};
    viewer.axes = orientation(0., 0.);
    double yoff = argc > 1 ? .001 * std::atof(argv[1]) : 0.;
    double zoff = argc > 2 ? .001 * std::atof(argv[2]) : 0.;
    V3 pivot = eyewear::pivot + V3{0, yoff, zoff};
    constexpr int limits[] = {0,   30,  60,  75,  90,  100, 105, 110, 115, 120, 125,
                              130, 135, 140, 145, 150, 155, 160, 165, 170, 175, 180};
    Counter stats[std::size(limits)]{};
    double zmin[9][14];
    for (auto &row : zmin) {
        std::fill(std::begin(row), std::end(row), 1.);
    }
    constexpr int yaws[9] = {0, 45, 65, 75, 85, 90, 100, 120, 180};
    constexpr int minimum[14] = {-84, -65, -55, -50, -45, -40, -35, -30, -25, -20, -15, 0, 0, 0};
    constexpr double aspect = 16. / 9.;
    constexpr double diagonal = std::sqrt(2.);
    double step = fly::length(eyewear::corner - pivot) * rad(.5) * diagonal;
    double nearRadius = 0.;
    for (int pan = -180; pan <= 180; ++pan) {
        for (int tilt = -84; tilt <= 84; ++tilt) {
            const auto head = orientation(rad(pan), rad(tilt));
            V3 p = eye + pivot + head.world(eyewear::corner - pivot);
            if (production) {
                double tanX = std::tan(rad(62)), tanY = tanX / aspect;
                auto camera = eyewear::view(viewer, 2. * std::atan(tanY), rad(pan), rad(tilt));
                p = camera.eye - viewer.centre;
                nearRadius = std::max(nearRadius,
                                      camera.nearPlane * std::sqrt(1. + tanX * tanX + tanY * tanY));
            }
            Nearest result;
            nearest(p, t, result);
            for (int i = 0; i < 9; ++i) {
                if (std::abs(pan) <= yaws[i]) {
                    for (int j = 0; j < 14; ++j) {
                        if (tilt >= minimum[j] && tilt <= (j == 13 ? 84 : j == 12 ? 65 : 45)) {
                            zmin[i][j] = std::min(zmin[i][j], result.squared);
                        }
                    }
                }
            }
            for (unsigned i = 0; i < std::size(limits); ++i) {
                if (std::abs(pan) <= limits[i] && (limits[i] || tilt == 0)) {
                    stats[i].add(shell, result, pan, tilt);
                }
            }
        }
    }
    if (production) {
        double margin = stats[std::size(limits) - 1].smallest - step - nearRadius;
        printf(
            "Near rectangle radius %.3f mm, interpolation bound %.3f mm, minimum margin %.3f mm\n",
            1000 * nearRadius, 1000 * step, 1000 * margin);
        if (margin < 0.) {
            return 2;
        }
    }
    printf("pivot %.3f,%.3f,%.3f\n", pivot.x, pivot.y, pivot.z);
    puts("pan,count,minimum_mm,at_pan,at_tilt,finish,id,legacy35mmNear68,legacy35mmNear124");
    for (unsigned i = 0; i < std::size(limits); ++i) {
        stats[i].report(limits[i]);
    }
    puts("pan -84 -65 -55 -50 -45 -40 -35 -30 -25 -20 -15    0 +65 +84");
    for (int i = 0; i < 9; ++i) {
        printf("%3d", yaws[i]);
        for (double q : zmin[i]) {
            printf(" %3.0f", 1000. * std::sqrt(q));
        }
        puts("");
    }
}
