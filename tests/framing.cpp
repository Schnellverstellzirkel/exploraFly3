#include "framing.hpp"

#include <chrono>
#include <cstdio>

using namespace fly;
using namespace fly::wyvern;

namespace {
constexpr double pillar = .185;

bool hit(V3 d, V3 p, V3 q, V3 r) {
    V3 e = q - p, f = r - p, g = eye - p;
    V3 h = cross(d, f), k = cross(g, e);
    double det = dot(e, h);
    if (std::abs(det) < 1.e-13) {
        return false;
    }
    double u = dot(g, h) / det, v = dot(d, k) / det;
    return u >= -1.e-6 && v >= -1.e-6 && u + v <= 1. + 1.e-6 && dot(f, k) / det > 0;
}

bool view(const Builder &b, size_t opaque) {
    int rays = 0, failed = 0;
    for (int pitch = -7; pitch <= 9; pitch += 2) {
        for (int yaw = -6; yaw <= 6; yaw += 2) {
            V3 d = orientation(rad(yaw), rad(pitch)).forward;
            int blocked = 0, covered = 0;
            for (size_t i = 0; i < b.indices.size(); i += 3) {
                auto p = [&](int j) { return b.vertices[b.indices[i + j]].point.xyz(); };
                if (hit(d, p(0), p(1), p(2))) {
                    (i < opaque ? blocked : covered)++;
                }
            }
            if (blocked || !covered) {
                if (failed++ < 4) {
                    printf("ray %d %d deg, %d opaque, %d glass\n", yaw, pitch, blocked, covered);
                }
            }
            ++rays;
        }
    }
    printf("clear field %d / %d centre rays\n", rays - failed, rays);
    return failed == 0;
}

bool geometry(const Builder &b, size_t opaque, size_t quarter) {
    int reversed = 0, degenerate = 0;
    auto first = b.vertices[b.indices[opaque]];
    double flat = 0, normal = 0;
    for (size_t i = 0; i < b.indices.size(); i += 3) {
        auto at = [&](int j) -> const Vertex & { return b.vertices.at(b.indices.at(i + j)); };
        const auto &a = at(0), &v = at(1), &w = at(2);
        V3 e = cross(v.point.xyz() - a.point.xyz(), w.point.xyz() - a.point.xyz());
        if (norm2(e) <= 1.e-20) {
            ++degenerate;
        } else if (dot(e, a.normal.xyz() + v.normal.xyz() + w.normal.xyz()) <= 0.) {
            if (reversed++ < 5) {
                printf("triangle %zu reversed, finish %.0f %.0f, pos %.5f %.5f %.5f\n", i / 3,
                       a.point.w, a.param.w, a.point.x, a.point.y, a.point.z);
            }
        }
        for (int j = 0; j < 3; ++j) {
            const Vertex &vert = at(j);
            if (!(vert.param.z == 0 && vert.param.w == a.param.w && vert.point.w == a.point.w &&
                  std::abs(norm2(vert.normal.xyz()) - 1.) < 1.e-6 && std::abs(vert.point.x) < .6 &&
                  vert.point.y > -1.60 && vert.point.y < 1.41 && vert.point.z > .85 &&
                  vert.point.z < 1.84 && vert.normal.w > 0 && vert.normal.w <= 1.)) {
                printf("invalid vertex %u\n", b.indices[i + j]);
                return false;
            }
            if (i >= opaque) {
                if (vert.point.w != float(windscreen)) {
                    return false;
                }
                if (i >= quarter) {
                    continue;
                }
                flat = std::max(
                    flat, std::abs(dot(vert.point.xyz() - first.point.xyz(), first.normal.xyz())));
                normal = std::max(normal, norm2(vert.normal.xyz() - first.normal.xyz()));
            }
        }
    }
    printf("planarity %.3f micrometres, max normal error %.2g, %d inverted, %d degenerate\n",
           flat * 1.e6, std::sqrt(normal), reversed, degenerate);
    return flat < 3.e-7 && normal < 1.e-12 && reversed == 0 && degenerate == 0;
}

bool joins(const Builder &b, size_t opaque, size_t quarter) {
    // Every glass boundary vertex must coincide with the rubber seal,
    // including the two transitions from arcs to straight edges.
    unsigned matched = 0, shell = 0, handle = 0;
    for (size_t i = opaque; i < quarter; i += 3) {
        for (int j : {1, 2}) {
            const auto &p = b.vertices[b.indices[i + j]];
            bool seated = false;
            for (const auto &v : b.vertices) {
                if (v.point.w == float(paint) && v.param.w == 8 &&
                    norm2(v.point.xyz() - p.point.xyz()) < 1.e-16) {
                    seated = true;
                    break;
                }
            }
            if (!seated || p.param.x < -.0001 || p.param.x > 1.0001 || p.param.y < -.0001 ||
                p.param.y > 1.0001) {
                return false;
            }
        }
        ++matched;
    }
    for (const auto &v : b.vertices) {
        V3 p = v.point.xyz();
        if (v.point.w == float(paint) && v.param.w == 7) {
            double lift = -p.x - halfHull(p.y, p.z);
            if (!(lift > 0 && lift < .005 && std::abs(p.y - .702) <= .0501 &&
                  std::abs(p.z - .971) <= .0151)) {
                return false;
            }
            ++handle;
        }
        if (v.point.w == float(paint) && v.param.w == 1 && std::abs(p.y - aftBow) < 1.e-6) {
            double t = .5 + std::asin(std::clamp(p.x / railPoint(aftBow).x, -1., 1.)) / pi;
            if (norm2(p - hoodPoint(t, aftBow)) < 1.e-7) {
                ++shell;
            }
        }
    }
    printf("%u sealed glass edges, %u fairing stations on hood, %u flush lever vertices\n", matched,
           shell, handle);
    return matched >= 16 && shell >= 17 && handle >= 5;
}

bool sideWindows(const Builder &b, size_t quarter) {
    // Sample all three boundary curves and require a unique triangular
    // apex on each side. The bow and the sill come from the parent loft.
    // Independent intersection of the fixed bow and straight moulding.
    double lo = .5, hi = 1;
    for (int i = 0; i < 32; ++i) {
        double t = (lo + hi) * .5;
        auto p = arch(t);
        if (p.z > hoodLip(p.y)) {
            lo = t;
        } else {
            hi = t;
        }
    }
    double start = (lo + hi) * .5;
    auto corner = arch(start);
    unsigned matched = 0, apex = 0;
    double error = 0;
    for (size_t i = b.indices[quarter]; i < b.vertices.size(); ++i) {
        const auto &v = b.vertices[i];
        V3 p = v.point.xyz();
        double side = std::copysign(1., p.x), u = v.param.x, t = v.param.y;
        if (u < 0 || t < 0 || u + t > 1.000001 || v.point.w != float(windscreen)) {
            return false;
        }
        V3 reference;
        if (t == 0) {
            reference = arch(.5 + side * std::lerp(start - .5, pillar, u));
        } else if (u == 0) {
            double y = std::lerp(corner.y, frontPane(1, 1).y, t);
            reference = railPoint(y) + (corner - railPoint(corner.y)) * ((1 - t) * (1 - t));
            reference.x *= side;
        } else if (std::abs(u + t - 1.) < 1.e-6) {
            reference = frontPane(side, t);
        } else {
            continue;
        }
        if (t == 1.) {
            ++apex;
        }
        error = std::max(error, fly::length(p - reference));
        ++matched;
    }
    printf("%u quarter boundary vertices, %u apices, max error %.3f micrometres\n", matched, apex,
           1.e6 * error);
    return matched == 84 && apex == 2 && error < 1.e-6;
}

bool hoodChecks() {
    Builder b;
    b.vertices.reserve(900);
    b.indices.reserve(4800);
    hoodGlass(b);
    double error = 0, angle = 0;
    for (auto v : b.vertices) {
        V3 p = v.point.xyz();
        if (v.point.w != float(glass) || std::abs(norm2(v.normal.xyz()) - 1.) > 1.e-6) {
            return false;
        }
        double t = .5 + std::asin(p.x / railPoint(p.y).x) / pi;
        if (!std::isfinite(t)) {
            return false;
        }
        error = std::max(error, fly::length(p - hoodPoint(t, p.y)));
        if (v.param.x == 0 || v.param.x == 1) {
            error = std::max(error, std::abs(p.z - hoodLip(p.y)));
        }
        if (v.param.y == 0) {
            error = std::max(error, std::abs(p.y - aftBow));
        }
        if (v.param.y == 1) {
            error = std::max(error, fly::length(p - arch(t)));
        }
        constexpr double h = .00001;
        V3 dt = hoodPoint(t + h, p.y) - hoodPoint(t - h, p.y);
        V3 dy = hoodPoint(t, p.y + h) - hoodPoint(t, p.y - h);
        auto n = unit(cross(dt, dy));
        angle = std::max(angle, deg(fly::length(n - v.normal.xyz())));
    }
    for (size_t i = 0; i < b.indices.size(); i += 3) {
        auto at = [&](size_t j) { return b.vertices.at(b.indices.at(i + j)); };
        auto a = at(0), c = at(1), d = at(2);
        V3 n = cross(c.point.xyz() - a.point.xyz(), d.point.xyz() - a.point.xyz());
        if (dot(n, a.normal.xyz() + c.normal.xyz() + d.normal.xyz()) <= 0) {
            return false;
        }
    }
    printf("hood %zu vertices, %zu triangles, edge error %.3f micrometres, normal %.6f deg\n",
           b.vertices.size(), b.indices.size() / 3, error * 1.e6, angle);
    return b.vertices.size() == 861 && b.indices.size() == 4800 && error < 1.e-6 && angle < .001;
}

bool clearance(const Builder &b) {
    // Clip the central frame to the symmetry plane. The glare shield runs
    // from the instrument panel apex to 9 mm below the nose sill.
    constexpr double start = .625, end = 1.30;
    double gap = 1.;
    for (size_t i = 0; i < b.indices.size(); i += 3) {
        auto point = [&](int j) { return b.vertices[b.indices[i + j]].point.xyz(); };
        for (int j = 0; j < 3; ++j) {
            V3 a = point(j), c = point((j + 1) % 3);
            if (a.x * c.x > 0) {
                continue;
            }
            V3 p = a.x == 0 ? a : a + (c - a) * (a.x / (a.x - c.x));
            if (p.y < start || p.y > end) {
                continue;
            }
            double z = std::lerp(1.34, railPoint(end).z - .009, (p.y - start) / (end - start));
            gap = std::min(gap, p.z - z);
        }
    }
    printf("minimum clearance above central glare shield %.2f mm\n", 1.e3 * gap);
    return gap > .003 && gap < .05;
}

bool mirrorOptics(const Builder &b) {
    // Compare the interpolated normal at a triangle hit with a ray cast
    // against the analytic sphere from the same head position.
    constexpr V3 pole = mirrorCentre;
    constexpr double radius = mirrorRadius;
    V3 centre = pole - radius * unit(unit(eye - pole) + unit(mirrorAim));
    auto reflect = [](V3 d, V3 n) { return d - 2 * dot(d, n) * n; };
    double maximum = 0, squared = 0;
    int samples = 0;
    for (size_t i = 0; i < b.indices.size(); i += 3) {
        auto at = [&](int j) -> const Vertex & { return b.vertices[b.indices[i + j]]; };
        if (at(0).point.w != float(steel) || at(0).param.w != -1) {
            continue;
        }
        for (int a = 0; a <= 4; ++a) {
            for (int c = 0; c <= 4 - a; ++c) {
                V3 p{}, n{};
                int j = 0;
                for (double t : {a * .25, c * .25, (4 - a - c) * .25}) {
                    p += at(j).point.xyz() * t;
                    n += at(j++).normal.xyz() * t;
                }
                for (V3 shift : {V3{}, east * .05, east * -.05, zenith * .03, zenith * -.03}) {
                    V3 q = eye + shift - centre, ray = unit(p - eye - shift);
                    double k = dot(q, ray);
                    double d = k * k - norm2(q) + radius * radius;
                    if (!(d > 0 && k < 0)) {
                        return false;
                    }
                    V3 reference = unit(q - (k + std::sqrt(d)) * ray);
                    V3 delta = reflect(ray, unit(n)) - reflect(ray, reference);
                    double error = deg(2 * std::asin(.5 * fly::length(delta)));
                    maximum = std::max(maximum, error);
                    squared += error * error;
                    ++samples;
                }
            }
        }
    }
    if (!samples) {
        return false;
    }
    printf("mirror %d rays, sphere reflection RMS %.4f deg max %.4f deg\n", samples,
           std::sqrt(squared / samples), maximum);
    return maximum < .30;
}

void benchmark(Builder &b, const char *label, auto build) {
    using Clock = std::chrono::steady_clock;
    constexpr int batch = 8;
    std::array<double, 128> times;
    for (auto &us : times) {
        auto start = Clock::now();
        for (int i = 0; i < batch; ++i) {
            b.vertices.clear();
            b.indices.clear();
            build(b);
        }
        us = std::chrono::duration<double>(Clock::now() - start).count() * 1.e6 / batch;
    }
    std::sort(times.begin(), times.end());
    printf("%s median %.2f us p95 %.2f us p99 %.2f us (%zu batches x %d)\n", label, times[64],
           times[121], times[126], times.size(), batch);
}
} // namespace

int main(int argc, char **) {
    Builder b;
    b.vertices.reserve(5000);
    b.indices.reserve(22500);
    b.part = 6;
    b.detail = 3;
    b.occlusion = .5;
    framing(b);
    if (b.part != 6 || b.detail != 3 || b.occlusion != .5) {
        return 1;
    }
    b.part = b.detail = 0;
    b.occlusion = 1;
    size_t opaque = b.indices.size();
    armourGlass(b);
    size_t quarter = b.indices.size();
    quarterGlass(b, pillar);
    printf("%zu vertices, %zu opaque + %zu pane triangles, %zu packed bytes\n", b.vertices.size(),
           opaque / 3, (b.indices.size() - opaque) / 3,
           sizeof(Vertex) * b.vertices.size() + sizeof(uint32_t) * b.indices.size());
    if (b.vertices.size() > 5000 || b.indices.size() > 22500 || b.indices.size() <= opaque ||
        b.indices.size() % 3 || !geometry(b, opaque, quarter) || !view(b, opaque) ||
        !joins(b, opaque, quarter) || !sideWindows(b, quarter) || !clearance(b) ||
        !mirrorOptics(b) || !hoodChecks()) {
        return 2;
    }
    if (argc > 1) {
        benchmark(b, "framing and windscreen", [](Builder &mesh) {
            framing(mesh);
            armourGlass(mesh);
            quarterGlass(mesh, pillar);
        });
        benchmark(b, "trimmed hood", hoodGlass);
        benchmark(b, "uncut hood", [](Builder &mesh) {
            mesh.patch(glass, 48, 24, [](double u, double v) {
                return hoodPoint(u, std::lerp(aftBow, arch(u).y, v));
            });
        });
    }
}
