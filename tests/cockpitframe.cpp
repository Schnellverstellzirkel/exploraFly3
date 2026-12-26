#include "cockpit.hpp"
#include "framing.hpp"
#include <chrono>
#include <cstdio>

using namespace fly;
namespace w = fly::wyvern;

namespace {
// The hood-release grip is above the sill inside the sliding canopy.
// The fuselage ellipse ends at the rail and the hood has its own section.
double skin(V3 p) {
    auto rail = w::railPoint(p.y);
    if (p.z > rail.z && p.y > -.59 && p.y < .28) {
        double height = w::hoodPoint(.5, p.y).z - rail.z;
        double u = (p.z - rail.z) / height;
        return rail.x * std::sqrt(std::max(0., 1. - u * u));
    }
    return w::halfHull(p.y, p.z);
}

bool hits(const w::Model &b, V3 p, V3 d, double limit = 10.) {
    for (size_t i = 0; i < b.indices.size(); i += 3) {
        auto a = b.vertices[b.indices[i]].point.xyz();
        auto e = b.vertices[b.indices[i + 1]].point.xyz() - a;
        auto f = b.vertices[b.indices[i + 2]].point.xyz() - a;
        V3 h = cross(d, f), s = p - a;
        double det = dot(e, h);
        if (det <= 1e-14) {
            continue;
        }
        double u = dot(s, h);
        if (u < 0 || u > det) {
            continue;
        }
        V3 q = cross(s, e);
        double v = dot(d, q);
        double along = dot(f, q);
        if (v >= 0 && u + v <= det && along > 0 && along <= limit * det) {
            return true;
        }
    }
    return false;
}

// The canopy guide is part of the exterior draw. Verify that each
// internal attachment reaches its physical support behind the lining.
int checkMounts() {
    w::Builder frame;
    w::framing(frame);
    int total = 0, failed = 0;
    auto attached = [&](V3 p, double depth) {
        ++total;
        if (!hits(frame, p, east * std::copysign(1., p.x), depth)) {
            std::printf("Unsupported bracket at %.4f, %.4f, %.4f m\n", p.x, p.y, p.z);
            ++failed;
        }
    };
    for (double side : {-1., 1.}) {
        double station = side < 0 ? .153 : .116;
        double half = side < 0 ? .030 : .042;
        for (double y : {station - half, station + half}) {
            for (double z : {-.009, .009}) {
                attached({side * .365, y, w::hoodLip(y) - .042 + z}, .008);
            }
        }
        attached({side * .365, .050, 1.103}, .014);
    }
    attached({-.345, .136, 1.096}, .034);
    attached({-.347, -.088, 1.095}, .028);
    std::printf("Hood hardware %d of %d mounts seated\n", total - failed, total);
    return failed;
}

// Inflate each finite cylinder in both axial and radial directions. Cut
// the static triangles at the end planes, then test in YZ. An additional
// half step of arc length covers intermediate lever positions by the
// triangle inequality, including turns near full power.
bool clear(const w::Model &b, double x, double halfWidth, double radius, double margin) {
    constexpr int halfSteps = 80;
    double turn = std::asin(.077 / .140);
    double r = radius + margin + .140 * turn / (2 * halfSteps);
    std::array<V3, 2 * halfSteps + 1> arc;
    for (int k = -halfSteps; k <= halfSteps; ++k) {
        double a = turn * k / halfSteps;
        arc[k + halfSteps] = {0., .056 + .14 * std::sin(a), .862 + .14 * std::cos(a)};
    }
    for (size_t i = 0; i < b.indices.size(); i += 3) {
        V3 polygon[7], clip[7];
        int count = 3;
        for (int j = 0; j < count; ++j) {
            polygon[j] = b.vertices[b.indices[i + j]].point.xyz();
        }
        if (std::max({polygon[0].z, polygon[1].z, polygon[2].z}) < arc[0].z - r) {
            continue;
        }
        for (double side : {1., -1.}) {
            int n = 0;
            for (int j = 0; j < count; ++j) {
                auto p = polygon[j], q = polygon[(j + 1) % count];
                double u = halfWidth + margin - side * (p.x - x);
                double v = halfWidth + margin - side * (q.x - x);
                if (u >= 0) {
                    clip[n++] = p;
                }
                if ((u < 0) != (v < 0)) {
                    clip[n++] = p + (q - p) * (u / (u - v));
                }
            }
            count = n;
            std::copy_n(clip, count, polygon);
        }
        if (count < 3) {
            continue;
        }
        for (int j = 0; j < count; ++j) {
            polygon[j].x = 0;
        }
        for (auto grip : arc) {
            bool pos = false, neg = false;
            for (int j = 0; j < count; ++j) {
                V3 p = polygon[j] - grip, e = polygon[(j + 1) % count] - polygon[j];
                if (norm2(p) < r * r) {
                    return false;
                }
                if (norm2(e) <= 1e-25) {
                    continue;
                }
                double t = std::clamp(-dot(p, e) / norm2(e), 0., 1.);
                if (norm2(p + e * t) < r * r) {
                    return false;
                }
                auto side = cross(p, e).x;
                pos |= side > 0;
                neg |= side < 0;
            }
            if (pos != neg) {
                return false;
            }
        }
    }
    return true;
}

double sweepClearance(const w::Model &b) {
    double lo = 0., hi = .025;
    for (int k = 0; k < 15; ++k) {
        double m = .5 * (lo + hi);
        if (clear(b, -.292, .045, .026, m) && clear(b, -.2375, .0095, .022, m)) {
            lo = m;
        } else {
            hi = m;
        }
    }
    return lo;
}
} // namespace

int main() {
    using Clock = std::chrono::steady_clock;
    w::Builder b;
    b.part = 8;
    b.detail = 7;
    b.occlusion = .63f;
    b.vertices.reserve(16384);
    b.indices.reserve(49152);
    double samples[201];
    for (double &ms : samples) {
        b.vertices.clear();
        b.indices.clear();
        auto before = Clock::now();
        w::cockpitframe(b);
        ms = std::chrono::duration<double, std::milli>(Clock::now() - before).count();
        if (b.part != 8 || b.detail != 7 || b.occlusion != .63f) {
            return 1;
        }
    }
    std::sort(std::begin(samples), std::end(samples));
    int bad = 0;
    double maxEscape = 0.;
    std::array<int, w::seatFrame + 1> counts{};
    for (auto v : b.vertices) {
        V3 p = v.point.xyz();
        if (!(std::abs(norm2(v.normal.xyz()) - 1.) < 2e-6 && norm2(p) < 6. && p.z >= .29199 &&
              p.z <= 1.198 && std::abs(p.x) < .400 && v.normal.w > 0 && v.normal.w <= 1 &&
              v.param.z == 0 && std::isfinite(v.param.x + v.param.y + v.param.w))) {
            ++bad;
        }
        maxEscape = std::max(maxEscape, std::abs(p.x) - skin(p));
    }
    std::vector<bool> used(b.vertices.size());
    for (size_t i = 0; i < b.indices.size(); i += 3) {
        auto a = b.vertices.at(b.indices.at(i)), c = b.vertices.at(b.indices.at(i + 1));
        auto d = b.vertices.at(b.indices.at(i + 2));
        for (int j = 0; j < 3; ++j) {
            used[b.indices[i + j]] = true;
        }
        V3 q = cross(c.point.xyz() - a.point.xyz(), d.point.xyz() - a.point.xyz());
        V3 n = a.normal.xyz() + c.normal.xyz() + d.normal.xyz();
        if (!(norm2(q) > 1e-21 && dot(q, n) > 0 && a.point.w == c.point.w &&
              a.point.w == d.point.w && a.param.w == c.param.w && a.param.w == d.param.w)) {
            if (++bad < 8) {
                std::printf("invalid triangle %zu at %.4f,%.4f,%.4f material %.0f\n", i / 3,
                            a.point.x, a.point.y, a.point.z, a.point.w);
            }
        }
        ++counts.at(size_t(a.point.w));
    }
    auto bytes = b.vertices.size() * sizeof(w::Vertex) + b.indices.size() * sizeof(uint32_t);
    auto unused = std::count(used.begin(), used.end(), false);
    std::printf(
        "%zu vertices, %zu triangles, %zu bytes, %td unused, %d invalid, hull escape %.3f mm\n"
        "Build p50 %.4f p95 %.4f p99 %.4f ms, placard/dial/head triangles %d/%d/%d\n",
        b.vertices.size(), b.indices.size() / 3, bytes, unused, bad, maxEscape * 1000, samples[100],
        samples[190], samples[198], counts[w::placard], counts[w::dial], counts[w::screws]);
    int misses = 0, rays = 0;
    for (double offset : {-.065, 0., .065}) {
        V3 p = w::eye + V3{offset, 0, -.5 * std::abs(offset)};
        for (int i = 0; i < 720; ++i) {
            double a = i * 2 * pi / 720;
            V3 d = V3{.254 * std::cos(a), .601 * std::sin(a) + .061, .850} - p;
            if (!hits(b, p, d)) {
                ++misses;
            }
            ++rays;
        }
    }
    auto clearance = sweepClearance(b);
    std::printf("Cockpit enclosure %d misses of %d rays, throttle clearance %.3f mm\n", misses,
                rays, clearance * 1000);
    return checkMounts() || bad || unused || misses || clearance < .0005 || maxEscape > .001 ||
           !counts[w::placard] || !counts[w::dial] || !counts[w::screws];
}
