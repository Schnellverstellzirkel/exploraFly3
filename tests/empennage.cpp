#include "empennage.hpp"
#include "empennage-contact.hpp"
#include "hinges.hpp"
#include <chrono>
#include <cstdio>
using namespace fly;
using namespace fly::wyvern;

namespace {
// First-order signed distance to the smooth section. A negative margin
// means a triangle can disappear behind the original fuselage.
double clearance(V3 p) {
    V3 d = hullSection(p.y);
    double r = .5 * (d.z - d.y);
    double x = p.x / d.x, z = (p.z - d.y - r) / r;
    return .5 * (x * x + z * z - 1.) / std::hypot(x / d.x, z / r);
}

double tabGap(V3 p, int part) {
    if (part == 14) {
        V3 d = verticalTail(p.z);
        double c = d.x - d.y;
        return std::abs(p.x) - c * halfThickness((d.x - p.y) / c, d.z);
    }
    V3 d = horizontalTail(std::abs(p.x));
    double c = d.x - d.y, t = (d.x - p.y) / c;
    return std::abs(p.z - d.z - c * (.3 - t) * std::tan(rad(-.8))) - c * halfThickness(t, .098);
}

V3 pivot(double side, double s) {
    if (side == 0) {
        return {0, rudder.position(s), s};
    }
    return {side * s, elevator.position(s), elevator.height(s)};
}

bool controls(const Builder &b) {
    std::array<int, 3> pins{}, tabs{};
    double maxError = 0, minSpan = 9, minTail = 9;
    for (auto v : b.vertices) {
        V3 p = v.point.xyz();
        int id = int(v.param.z);
        bool pin = id == 0 && int(v.point.w) == steel && p.z > 0;
        if (!pin && id == 0) {
            continue;
        }
        if (pin) {
            id = std::abs(p.x) < .1 ? 14 : p.x < 0 ? 12 : 13;
        }
        if (id < 12 || id > 14) {
            return false;
        }
        auto &line = id == 14 ? rudder : elevator;
        double side = id == 14 ? 0. : id == 12 ? -1. : 1.;
        V3 a = pivot(side, line.start), axis = unit(pivot(side, line.end) - a);
        double s = side == 0 ? p.z : p.x * side;
        minSpan = std::min({minSpan, s - line.start, line.end - s});
        if (pin) {
            pins[id - 12]++;
            maxError = std::max(maxError, fly::length(cross(axis, p - a)));
        } else {
            tabs[id - 12]++;
            minTail = std::min(minTail, line.position(s) - p.y);
        }
    }
    printf("Hinge radial extent %.3f, span margin %.3f, min. aft trim margin %.3f mm\n",
           1000 * maxError, 1000 * minSpan, 1000 * minTail);
    for (int k = 0; k < 3; ++k) {
        if (pins[k] == 0 || tabs[k] == 0) {
            return false;
        }
    }
    return maxError < .01201 && minSpan > .006 && minTail > .2;
}
} // namespace

int main() {
    Builder b;
    b.vertices.reserve(4000);
    b.indices.reserve(18000);
    b.part = 4;
    b.detail = 9;
    b.occlusion = .375f;
    empennage(b);
    if (b.part != 4 || b.detail != 9 || b.occlusion != .375f) {
        return 1;
    }
    int bad = 0, degenerate = 0;
    double doorMin = 10., channelMin = 10., hookLow = 10., hookAft = 10.;
    std::array<double, 3> tabMin{10., 10., 10.};
    Contact contact;
    for (auto v : b.vertices) {
        if (!(std::abs(norm2(v.normal.xyz()) - 1.) < 2e-6 && v.point.y >= tail && v.point.y < -4 &&
              std::abs(v.point.x) < 3.07 && v.point.z < 3.152 && v.point.z > -.84)) {
            printf("invalid vertex %.6f %.6f %.6f normal length %.6f\n", v.point.x, v.point.y,
                   v.point.z, fly::length(v.normal.xyz()));
            return 2;
        }
    }
    for (size_t i = 0; i < b.indices.size(); i += 3) {
        auto a = b.vertices.at(b.indices.at(i));
        auto u = b.vertices.at(b.indices.at(i + 1));
        auto v = b.vertices.at(b.indices.at(i + 2));
        if (a.param.z != u.param.z || a.param.z != v.param.z || a.point.w != u.point.w ||
            a.point.w != v.point.w) {
            return 3;
        }
        V3 p = a.point.xyz();
        if (p.z < -.1 && p.y < -6.9) {
            hookLow = std::min(hookLow, p.z);
            hookAft = std::min(hookAft, p.y);
        }
        bool door = int(a.point.w) == paint && a.param.w == 0 && p.z < -.4 && p.y > -5.441;
        bool channel = int(a.point.w) == dark && a.normal.w < .6f;
        int part = int(a.param.z);
        if (part != 0 &&
            (part < 12 || part > 14 || (part == 12 && p.x > 0) || (part == 13 && p.x < 0))) {
            return 6;
        }
        // Distinguish the full sheet from narrow attachment eyes, even if a
        // sheet vertex falls within the span of the eye.
        auto station = [&](const Vertex &q) { return part == 14 ? q.point.z : q.point.x; };
        auto [lo, hi] = std::minmax({station(a), station(u), station(v)});
        bool tab = part >= 12 && int(a.point.w) == paint && hi - lo > .06f;
        if (door || channel || tab) {
            contact.add(door ? 0 : channel ? 1 : part - 10, a, u, v);
            for (int j = 0; j <= 8; j++) {
                for (int k = 0; k + j <= 8; k++) {
                    V3 q = p + (u.point.xyz() - p) * (j / 8.) + (v.point.xyz() - p) * (k / 8.);
                    auto &gap = tab ? tabMin[part - 12] : door ? doorMin : channelMin;
                    gap = std::min(gap, tab ? tabGap(q, part) : clearance(q));
                }
            }
        }
        V3 n = cross(u.point.xyz() - p, v.point.xyz() - p);
        if (norm2(n) < 1e-20) {
            ++degenerate;
        }
        if (dot(n, a.normal.xyz() + u.normal.xyz() + v.normal.xyz()) <= 0) {
            if (++bad < 6) {
                printf("bad winding at triangle %zu, P %.5f %.5f %.5f\n", i / 3, p.x, p.y, p.z);
            }
        }
    }
    size_t bytes = b.vertices.size() * sizeof(Vertex) + b.indices.size() * sizeof(uint32_t);
    printf("%zu vertices, %zu triangles, %zu bytes, %d degenerate, %d bad winding\n",
           b.vertices.size(), b.indices.size() / 3, bytes, degenerate, bad);
    if (degenerate || bad) {
        return 4;
    }
    if (!controls(b)) {
        return 8;
    }
    if (!contact.valid()) {
        return 9;
    }
    printf("Min. smooth-body margins doors %.3f, recess %.3f mm, hook reaches %.3f aft and %.3f "
           "vertical\n",
           doorMin * 1000., channelMin * 1000., hookAft, hookLow);
    if (!(doorMin > .0004 && doorMin < .004 && channelMin > .0001 && channelMin < .003 &&
          hookAft < -6.98 && hookLow < -.41)) {
        return 5;
    }
    printf("Min. tab margins %.3f, %.3f, %.3f mm\n", tabMin[0] * 1000., tabMin[1] * 1000.,
           tabMin[2] * 1000.);
    for (double t : tabMin) {
        if (!(t > .0002 && t < .003)) {
            return 7;
        }
    }
    std::array<double, 257> timing;
    for (double &t : timing) {
        b.vertices.clear();
        b.indices.clear();
        auto start = std::chrono::steady_clock::now();
        empennage(b);
        t = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start)
                .count();
    }
    std::sort(timing.begin(), timing.end());
    printf("Build with reserved vectors p50 %.2f p95 %.2f p99 %.2f us\n", timing[128], timing[243],
           timing[253]);
}
