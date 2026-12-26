#include "cooling.hpp"
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <string_view>
using namespace fly;
using namespace fly::wyvern;

namespace {
void require(bool ok, const char *message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

// Axial ray against the emitted triangles. Neither the duct equations nor
// a screen-space mask can conceal an open seam in this check.
double firstY(const Builder &b, V3 p) {
    double y = -1;
    for (size_t i = 0; i < b.indices.size(); i += 3) {
        V3 a = b.vertices[b.indices[i]].point.xyz();
        V3 u = b.vertices[b.indices[i + 1]].point.xyz() - a;
        V3 v = b.vertices[b.indices[i + 2]].point.xyz() - a;
        V3 w = p - a;
        double d = u.x * v.z - u.z * v.x;
        if (std::abs(d) < 1e-14) {
            continue;
        }
        double s = (w.x * v.z - w.z * v.x) / d, t = (u.x * w.z - u.z * w.x) / d;
        if (s < 0 || t < 0 || s + t > 1) {
            continue;
        }
        double hit = a.y + s * u.y + t * v.y;
        if (hit < p.y) {
            y = std::max(y, hit);
        }
    }
    return y;
}

void annulus(const Builder &b) {
    double deepest = 0;
    int returns = 0;
    for (int i = 0; i < 127; i++) {
        double a = 2 * pi * (i + .33) / 127;
        for (double r : {.524, .546, .560, .573, .588}) {
            double y = firstY(b, {r * std::sin(a), 4.521, r * std::cos(a)});
            require(y >= rearRotor - 5 * foot - .00001, "Open axial path through annular duct");
            deepest = std::max(deepest, 4.059 - y);
            returns += std::abs(y - (rearRotor - 5 * foot)) < 1e-5;
        }
    }
    require(returns > 0, "The inlet has no axial paths to the screen");
    require(deepest > .84, "Annular inlet was collapsed");
    std::printf("Annulus    635 rays, %d reach the screen, %.3f m deepest\n", returns, deepest);
}

// Section the indexed triangles. The two walls have opposite winding,
// so the same signed polygon integral subtracts the gearbox area.
void flow(const Builder &b) {
    double smallest = 10, station = 0, gap = 1;
    for (int slice = 0; slice < 512; ++slice) {
        double y = std::lerp(rearRotor - 5 * foot, 4.059, (slice + .5) / 512);
        double area = 0, outer = 1, inner = 0;
        for (size_t i = 0; i < b.indices.size(); i += 3) {
            V3 t[]{b.vertices[b.indices[i]].point.xyz(), b.vertices[b.indices[i + 1]].point.xyz(),
                   b.vertices[b.indices[i + 2]].point.xyz()};
            if ((t[0].y < y) == (t[1].y < y) && (t[0].y < y) == (t[2].y < y)) {
                continue;
            }
            V3 ends[2]{};
            for (int j = 0; j < 3; j++) {
                V3 a = t[j], d = t[(j + 1) % 3] - a;
                if ((a.y < y) != (t[(j + 1) % 3].y < y)) {
                    ends[d.y > 0] = a + d * ((y - a.y) / d.y) - north * y;
                }
            }
            V3 p = ends[0], q = ends[1], d = q - p;
            area += .5 * (p.x * q.z - q.x * p.z);
            if (dot(cross(t[1] - t[0], t[2] - t[0]), p) < 0) {
                V3 footpoint = p - d * std::clamp(dot(p, d) / norm2(d), 0., 1.);
                outer = std::min(outer, norm2(footpoint));
            } else {
                inner = std::max({inner, norm2(p), norm2(q)});
            }
        }
        require(outer < 1 && inner > 0, "Missing intake wall");
        gap = std::min(gap, std::sqrt(outer) - std::sqrt(inner));
        if (std::abs(area) < smallest) {
            smallest = std::abs(area);
            station = y;
        }
    }
    // Ideal choked mass flow, gamma=1.4, at standard sea-level total
    // conditions. Compare with the nominal compressor demand in RM E50K24.
    double capacity = smallest * 101325 * std::sqrt(1.4 / (287.05 * 288.15)) / std::pow(1.2, 3);
    require(gap > 0 && capacity > 54.2 * .45359237, "Python inlet too small");
    std::printf("Throat     %.4f m2 at y %.4f, %.1f mm clearance, ideal %.2f kg/s\n", smallest,
                station, gap * 1000, capacity);
}

void joints(const Builder &b) {
    Builder shell;
    shell.fuselage();
    int seams = 0;
    double worst = 1.;
    for (auto &v : b.vertices) {
        V3 p = v.point.xyz();
        if (v.point.w != float(body) || std::abs(p.y - 4.059) > 1e-5) {
            continue;
        }
        // The outside skin comes before the return in the complete mesh.
        // Both vertices must be present at this station.
        int matches = 0;
        for (auto &s : shell.vertices) {
            if (s.point.w != float(body) || norm2(p - s.point.xyz()) > 1e-12) {
                continue;
            }
            worst = std::min(worst, dot(s.normal.xyz(), v.normal.xyz()));
            require(std::abs(s.param.w - v.param.w) < 1e-5 &&
                        std::abs(s.param.x - v.param.x) < 1e-5,
                    "Discontinuous cowl paint chart");
            ++matches;
        }
        require(matches >= 2, "Unwelded cowl");
        ++seams;
    }
    require(seams == 64 && worst > .99999, "Cowl tangent discontinuity");
    // At every relative rotor phase each plate must extend inside the
    // inscribed circle of the opposing stationary spindle.
    auto overlap = [&](float part, double y, double radius, int sides) {
        int inner = 0, outer = 0;
        double guaranteed = radius * std::cos(pi / sides);
        for (auto &v : b.vertices) {
            if (v.point.w != float(dark) || v.param.z != part || std::abs(v.point.y - y) > 1e-5) {
                continue;
            }
            double r = std::hypot(v.point.x, v.point.z);
            inner += r < guaranteed;
            outer += r > radius;
        }
        require(inner == 64 && outer == 64, "Spinner seam opens at a different phase");
    };
    overlap(2, 4.540, .467, 64);
    overlap(2, 4.974, .432, 48);
    overlap(1, 4.991, .428, 48);
    for (int i = 0; i < 31; i++) {
        double a = 2 * pi * (i + .33) / 31;
        auto seal = [&](double r, double y) {
            V3 p{r * std::sin(a), y + .009, r * std::cos(a)};
            require(std::abs(firstY(b, p) - y) < 1e-5, "Missing spinner return");
        };
        seal(.473, 4.540);
        seal(.4345, 4.974);
        seal(.4345, 4.991);
    }
    std::printf("Joints     %d welds, min normal dot %.8f, 93 spinner rays\n", seams, worst);
}

void coolers(const Builder &b) {
    V3 previous{};
    for (double side : {-1., 1.}) {
        auto atRim = [&](V3 p) {
            return p.x * side > .45 && p.x * side < .85 && p.y > 2.42 && p.y < 2.55 && p.z < -.30;
        };
        double front = 0;
        for (auto &v : b.vertices) {
            V3 p = v.point.xyz();
            if (atRim(p)) {
                front = std::max(front, p.y);
            }
        }
        V3 centre{};
        int count = 0;
        for (auto &v : b.vertices) {
            V3 p = v.point.xyz();
            if (atRim(p) && p.y == front) {
                ++count;
                centre += p;
            }
        }
        require(count >= 16, "Missing rolled oil cooler rim");
        centre = centre / count;
        require(fly::length(centre - V3{side * .67, 2.46, -.52}) < .08,
                "Cooler outside photo envelope");
        if (side > 0) {
            previous.x = -previous.x;
            require(norm2(centre - previous) < 1e-14, "Cooler centre asymmetry");
        }
        previous = centre;
        int web = 0;
        double maxDepth = 0;
        for (auto &v : b.vertices) {
            V3 p = v.point.xyz();
            if (!atRim(p) || p.y != front) {
                continue;
            }
            double y = firstY(b, centre + (p - centre) * .48 + north * .04);
            require(y > 2.03 && y < 2.40, "Cooler wall or core discontinuity");
            maxDepth = std::max(maxDepth, front - y);
            web += std::abs(y - 2.130) < 1e-5;
        }
        require(maxDepth > .36, "Cooler mouth has no depth");
        require(web > 0 && web < count, "Missing or blocked cooler webs");
        std::printf("Cooler %+2.0f  (%.4f, %.4f, %.4f), %.3f m deep, %d/%d rays hit webs\n", side,
                    centre.x, centre.y, centre.z, maxDepth, web, count);
    }
}

void components(const Builder &b) {
    require(b.vertices.size() <= 5000 && b.indices.size() % 3 == 0, "Geometry budget");
    size_t moving[3]{};
    for (auto &v : b.vertices) {
        V3 p = v.point.xyz();
        require(std::isfinite(norm2(p)) && std::abs(norm2(v.normal.xyz()) - 1) < 1e-5,
                "Bad point or normal");
        require(v.normal.w >= 0 && v.normal.w <= 1, "Bad accessibility");
        require(v.param.z == 0 || v.param.z == 1 || v.param.z == 2, "Invalid motion group");
        if (v.point.w == float(spinner)) {
            moving[int(v.param.z)]++;
        }
        if (v.param.z == 0) {
            require(p.y < 4.541, "Stationary geometry in spinner path");
        } else if (v.point.w != float(dark)) {
            require(v.point.w == float(spinner), "Unrelated moving finish");
            double error = 0;
            if (v.param.z == 1) {
                double d = (p.y - 4.991) / (nose - 4.991);
                error = std::hypot(p.x, p.z) - .437 * std::sqrt(1 - d * d);
            } else {
                error = std::hypot(p.x, p.z) - std::lerp(.486, .437, (p.y - 4.54) / (4.974 - 4.54));
            }
            require(error > -.0016 && error < .0022, "Spinner stud detached from skin");
        }
    }
    require(moving[1] && moving[2] && moving[1] == moving[2], "Unbalanced spinner fittings");
    for (size_t i = 0; i < b.indices.size(); i += 3) {
        auto &a = b.vertices.at(b.indices[i]);
        auto &c = b.vertices.at(b.indices[i + 1]);
        auto &d = b.vertices.at(b.indices[i + 2]);
        require(a.point.w == c.point.w && a.point.w == d.point.w && a.param.z == c.param.z &&
                    a.param.z == d.param.z,
                "Mixed triangle");
        V3 n = cross(c.point.xyz() - a.point.xyz(), d.point.xyz() - a.point.xyz());
        require(norm2(n) > 1e-20, "Collapsed triangle");
        require(dot(n, a.normal.xyz() + c.normal.xyz() + d.normal.xyz()) > 0,
                "Inside-out triangle");
    }
    std::printf("Cooling    %zu vertices, %zu triangles, %zu mesh bytes, %zu/%zu stud vertices\n",
                b.vertices.size(), b.indices.size() / 3,
                b.vertices.size() * sizeof(Vertex) + b.indices.size() * sizeof(uint32_t), moving[1],
                moving[2]);
}

void benchmark(Builder &b) {
    std::array<double, 257> microseconds{};
    size_t nv = b.vertices.capacity(), ni = b.indices.capacity();
    for (auto &us : microseconds) {
        b.vertices.clear();
        b.indices.clear();
        auto start = std::chrono::steady_clock::now();
        cooling(b);
        us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start)
                 .count();
        require(nv == b.vertices.capacity() && ni == b.indices.capacity(),
                "Unexpected reallocation");
    }
    std::sort(microseconds.begin(), microseconds.end());
    std::printf("Append     %.1f median, %.1f p95, %.1f p99 us\n", microseconds[128],
                microseconds[243], microseconds[253]);
}
} // namespace

int main(int argc, char **argv) try {
    Builder b;
    b.part = 8;
    b.detail = 5;
    b.occlusion = .615f;
    cooling(b);
    require(b.part == 8 && b.detail == 5 && b.occlusion == .615f, "Builder state leaked");
    components(b);
    annulus(b);
    flow(b);
    joints(b);
    coolers(b);
    if (argc > 1 && std::string_view(argv[1]) == "--time") {
        benchmark(b);
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
