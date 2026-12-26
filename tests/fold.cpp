#include "fold.hpp"
#include "foil.hpp"
#include "sweep.hpp"
#include <chrono>
#include <cstdio>
#include <numeric>
#include <stdexcept>

using namespace fly;
using namespace fly::wyvern;

namespace {
void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

struct Triangle {
    V3 p, ab, ac;
    double det;
};

// Independent geometric reference. Intersect the actual raster mesh along
// local z, including the loft's chord and span tessellation errors.
struct Skin {
    std::vector<Triangle> triangles;

    Skin(const Builder &b, size_t count) {
        for (size_t i = 0; i < count; i += 3) {
            auto v = [&](int j) { return b.vertices[b.indices[i + j]].point.xyz(); };
            auto a = v(0), c = v(1), d = v(2);
            if (std::max({a.x, c.x, d.x}) < 2. || std::min({a.x, c.x, d.x}) > 3.) {
                continue;
            }
            double det = cross(c - a, d - a).z;
            if (std::abs(det) > 1e-10) {
                triangles.push_back({a, c - a, d - a, det});
            }
        }
    }

    double height(double x, double y, int face) const {
        for (const auto &t : triangles) {
            if (t.det * face <= 0) {
                continue;
            }
            auto dp = V3{std::abs(x), y, 0} - t.p;
            double u = cross(dp, t.ac).z / t.det, v = cross(t.ab, dp).z / t.det;
            if (u >= -1e-6 && v >= -1e-6 && u + v <= 1.000001) {
                return t.p.z + u * t.ab.z + v * t.ac.z;
            }
        }
        throw std::runtime_error("fitting misses the rendered wing");
    }
};

// Shared indices connect each stamped part. Connect separate parts only at
// actual triangle crossings. A coplanar overlap alone fails this test.
struct Face {
    V3 p[3];
    V3 lo, hi;
    size_t index;

    Face(const Builder &b, size_t i) : index(b.indices[i]) {
        for (int j = 0; j < 3; j++) {
            p[j] = b.vertices[b.indices[i + j]].point.xyz();
        }
        auto [a, d, c] = p;
        lo = {std::min({a.x, d.x, c.x}), std::min({a.y, d.y, c.y}), std::min({a.z, d.z, c.z})};
        hi = {std::max({a.x, d.x, c.x}), std::max({a.y, d.y, c.y}), std::max({a.z, d.z, c.z})};
    }

    bool cuts(const Face &other) const {
        for (int i = 0, j = 2; i < 3; j = i++) {
            V3 ray = p[i] - p[j];
            V3 a = other.p[0] - p[j], d = other.p[1] - p[j], c = other.p[2] - p[j];
            double u = dot(ray, cross(a, d)), v = dot(ray, cross(d, c)), w = dot(ray, cross(c, a));
            if (std::min({u, v, w}) < 0 && std::max({u, v, w}) > 0) {
                continue;
            }
            double det = u + v + w;
            if (det == 0) {
                continue;
            }
            double t = dot(a, cross(d, c)) / det;
            if (t > 0 && t < 1) {
                return true;
            }
        }
        return false;
    }

    bool meets(const Face &other) const {
        if (hi.x < other.lo.x || lo.x > other.hi.x || hi.y < other.lo.y || lo.y > other.hi.y ||
            hi.z < other.lo.z || lo.z > other.hi.z) {
            return false;
        }
        return cuts(other) || other.cuts(*this);
    }
};

void checkContact(const Builder &b, size_t start, size_t ix) {
    std::vector<size_t> index(b.vertices.size());
    std::iota(index.begin() + start, index.end(), start);
    auto root = [&](size_t i) {
        while (index[i] != i) {
            index[i] = index[index[i]];
            i = index[i];
        }
        return i;
    };
    auto join = [&](size_t a, size_t c) {
        size_t x = root(a), y = root(c);
        index[std::max(x, y)] = std::min(x, y);
    };
    std::vector<Face> faces;
    for (size_t i = 0; i < b.indices.size(); i += 3) {
        Face f(b, i);
        if (i < ix && ((f.lo.x > -2. && f.hi.x < 2.) || f.hi.x < -3. || f.lo.x > 3. || f.hi.y < 0 ||
                       f.lo.y > 1.3)) {
            continue;
        }
        faces.push_back(f);
        join(f.index, b.indices[i + 1]);
        join(f.index, b.indices[i + 2]);
    }
    size_t components = 0;
    std::vector<unsigned> members(index.size()), uses(index.size());
    for (size_t i = start; i < index.size(); i++) {
        components += root(i) == i;
        ++members[root(i)];
    }
    // Both open ends of each retaining wire must disappear into the nut.
    // Use the actual convex side and end planes of each hexagonal head.
    for (size_t i = ix; i < b.indices.size(); ++i) {
        ++uses[b.indices[i]];
    }
    size_t ends = 0;
    double embed = 1;
    for (size_t i = start; i < index.size(); ++i) {
        if (members[root(i)] != 36 || uses[i] != 3 || b.vertices[i].param.w != 3) {
            continue;
        }
        ++ends;
        V3 p = b.vertices[i].point.xyz();
        double depth = -1;
        for (size_t j = start; j < index.size(); ++j) {
            if (members[j] != 12 || b.vertices[j].param.w != 4 ||
                norm2(b.vertices[j].point.xyz() - p) > .04 * .04) {
                continue;
            }
            double gap = 1;
            for (const auto &f : faces) {
                if (root(f.index) != j) {
                    continue;
                }
                V3 n = unit(cross(f.p[1] - f.p[0], f.p[2] - f.p[0]));
                gap = std::min(gap, dot(n, f.p[0] - p));
            }
            depth = std::max(depth, gap);
        }
        embed = std::min(embed, depth);
    }
    printf("%zu wire rim samples, minimum embed %.3f mm\n", ends, embed * 1000);
    require(ends == 32 && embed > .00005 && embed < .004, "unseated retaining wire");
    for (auto &a : faces) {
        if (a.index < start) {
            continue;
        }
        for (auto &d : faces) {
            if (&a == &d) {
                break;
            }
            if (root(a.index) != root(d.index) && a.meets(d)) {
                join(a.index, d.index);
            }
        }
    }
    size_t loose = 0;
    for (size_t i = start; i < index.size(); ++i) {
        if (root(i) == i) {
            auto p = b.vertices[i].point;
            printf("loose part %zu, finish %.0f at %.5f,%.5f,%.5f\n", i - start,
                   b.vertices[i].param.w, p.x, p.y, p.z);
            ++loose;
        }
    }
    printf("%zu indexed pieces, %zu unattached\n", components, loose);
    require(loose == 0, "unattached hardware");
}

void measure(Builder &b) {
    std::array<double, 257> times;
    size_t v = b.vertices.size(), i = b.indices.size();
    auto vc = b.vertices.capacity(), ic = b.indices.capacity();
    for (double &us : times) {
        auto start = std::chrono::steady_clock::now();
        fold(b);
        us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start)
                 .count();
        require(vc == b.vertices.capacity() && ic == b.indices.capacity(),
                "allocation in reserved builder");
        b.vertices.resize(v);
        b.indices.resize(i);
    }
    std::sort(times.begin(), times.end());
    printf("257 static builds, CPU median %.2f us, p95 %.2f us, p99 %.2f us\n", times[128],
           times[243], times[253]);
}

// Project each lens and the nearest steel bezel onto the recovered lens
// axis. A dark lens that still stands proud would be a ground configuration.
void checkLenses(const Builder &b, size_t start, const Skin &skin) {
    std::array<V3, 3> centres{}, axes{};
    std::array<int, 3> samples{};
    for (size_t i = start; i < b.vertices.size(); ++i) {
        const auto &v = b.vertices[i];
        if (v.param.w != 6) {
            continue;
        }
        auto p = v.point.xyz();
        int j = p.x < 0 ? 0 : (p.y > .71 ? 1 : 2);
        centres[j] += p;
        axes[j] += v.normal.xyz();
        ++samples[j];
        require(p.z > skin.height(p.x, p.y, 1), "lens hidden by wing");
    }
    double smallest = 1.;
    for (int j = 0; j < 3; ++j) {
        require(samples[j] > 0, "missing lens");
        V3 p = centres[j] / samples[j], axis = unit(axes[j]);
        double rim = -1, lens = -1;
        for (size_t i = start; i < b.vertices.size(); ++i) {
            const auto &v = b.vertices[i];
            V3 d = v.point.xyz() - p;
            if (norm2(d) > .035 * .035) {
                continue;
            }
            if (v.param.w == 3) {
                rim = std::max(rim, dot(axis, d));
            }
            if (v.param.w == 6) {
                lens = std::max(lens, dot(axis, d));
            }
        }
        smallest = std::min(smallest, rim - lens);
    }
    printf("minimum lens recess %.3f mm\n", smallest * 1000);
    require(smallest > .001 && smallest < .005, "fold warning lens not recessed");
}

// Recover both moving keys and their stop surfaces from uploaded-format
// geometry. Work in a right-wing frame, mirroring the left installation.
void checkSweep(Builder &b, size_t start, size_t ix, const Skin &skin) {
    double minimum = 1, lipGap = 1, overlap = 1, crownClear = 1;
    for (double side : {-1., 1.}) {
        double keyLo = 1, keyHi = -1, keyBottom = 1, aperture = 0;
        V3 origin{side * sweepPivotX, sweepPivotY, 0};
        auto local = [&](V3 p) {
            V3 d = p - origin;
            d.x *= side;
            return d;
        };
        std::vector<V3> crown;
        for (size_t j = start; j < b.vertices.size(); ++j) {
            auto &v = b.vertices[j];
            V3 q = local(v.point.xyz());
            double r = std::hypot(q.x, q.y);
            if (v.param.z == 19) {
                if (v.point.x * side < 0) {
                    continue;
                }
                require(r < .080 && v.point.z > -.56, "sweep part outside bearing");
                if (v.param.w == 7) {
                    keyLo = std::min(q.y, keyLo);
                    keyHi = std::max(q.y, keyHi);
                    keyBottom = std::min(q.z, keyBottom);
                }
                if (v.param.w == 3 && v.normal.z > .99) {
                    crown.push_back(q);
                    for (int i = 0; i <= 60; ++i) {
                        auto p = sweptPoint(v.point.xyz(), i / 60., 19);
                        crownClear = std::min(crownClear, q.z - skin.height(p.x, p.y, 1));
                    }
                }
            } else if (v.param.w == 8 && r < .050 && q.z > -.56) {
                aperture = std::max(r, aperture);
            }
        }
        require(crown.size() >= 16 && keyLo < 0 && keyHi > 0 && aperture > .040, "missing swivel");
        // The circular opening fits inside every supporting line of the cap.
        auto angle = [](V3 q) { return std::atan2(q.y, q.x); };
        std::sort(crown.begin(), crown.end(), [&](V3 a, V3 d) { return angle(a) < angle(d); });
        V3 u = crown.back();
        for (V3 v : crown) {
            double support = cross(u, v).z / std::hypot(u.x - v.x, u.y - v.y);
            overlap = std::min(overlap, support - aperture);
            u = v;
        }
        double fore = 1, aft = 1;
        for (size_t i = ix; i < b.indices.size(); i += 3) {
            if (b.vertices[b.indices[i]].param.z != 0) {
                continue;
            }
            std::array<V3, 3> points;
            double top = -1;
            for (int j = 0; j < 3; ++j) {
                points[j] = local(b.vertices[b.indices[i + j]].point.xyz());
                top = std::max(top, points[j].z);
            }
            auto [p0, p1, p2] = points;
            if (top < -.56 || std::min({p0.x, p1.x, p2.x}) > .080 ||
                std::max({p0.x, p1.x, p2.x}) < -.080 || std::min({p0.y, p1.y, p2.y}) > .080 ||
                std::max({p0.y, p1.y, p2.y}) < -.080) {
                continue;
            }
            if (top < keyBottom) {
                lipGap = std::min(lipGap, keyBottom - top);
                continue;
            }
            // Projection of a stop onto the across-key axis at sweep a is
            // x sin(a)+y cos(a). Its derivative is positive on [0,15 deg]
            // at every corner, hence each whole triangle. The two limiting
            // separating planes are therefore at opposite ends of travel.
            for (V3 p : points) {
                constexpr double a = rad(sweepDegrees);
                require(p.x * std::cos(a) > std::abs(p.y) * std::sin(a), "obstructed sweep arc");
                require(p.y * p0.y > 0, "stop crosses sweep path");
                if (p.y > 0) {
                    fore = std::min(fore, p.y - keyHi);
                } else {
                    aft = std::min(aft, keyLo - (p.x * std::sin(a) + p.y * std::cos(a)));
                }
            }
        }
        require(fore < .01 && aft < .01, "missing travel stop");
        minimum = std::min({minimum, fore, aft});
    }
    printf("sweep 0..15 deg, stop clearance %.3f mm, lip clearance %.3f mm, seal overlap %.3f mm, "
           "cap above wing %.3f mm\n",
           1000 * minimum, 1000 * lipGap, 1000 * overlap, 1000 * crownClear);
    require(minimum > .001 && lipGap > .001 && overlap > .001 && crownClear > .004,
            "sweep drive fit");
    // Check both half-pitch misalignment of the cap and maximum deflection.
    // Deflect the actual raster mesh too. A triangle under the fixed skirt
    // can have its outermost vertex in the transition region.
    auto original = b.vertices;
    for (double t : {.5, 1.}) {
        for (size_t i = 0; i < original.size(); ++i) {
            const auto &v = original[i];
            auto p = v.point.xyz();
            auto q = sweptPoint(p, t, int(v.param.z));
            if (i >= start) {
                V3 pivot{std::copysign(2.65, p.x), .56, 0};
                double angle = v.param.z == 19 ? std::copysign(rad(15) * t, p.x) : 0.;
                V3 expected = pivot + orientation(angle, 0).world(p - pivot);
                require(norm2(q - expected) < 1e-20, "sweep rotation or fixed mounting drift");
            }
            b.vertices[i].point = pack(q, v.point.w);
        }
        Skin deflected(b, ix);
        double shift = 0, embed = 1;
        for (size_t i = start; i < b.vertices.size(); ++i) {
            const auto &v = b.vertices[i];
            const auto p = v.point.xyz();
            if (v.normal.w == .52f &&
                (v.param.w == 0 || (v.param.w == 1 && std::abs(p.x) > 2.55))) {
                int face = p.z > -.56 ? 1 : -1;
                double z = deflected.height(p.x, p.y, face);
                shift = std::max(shift, std::abs(z - skin.height(p.x, p.y, face)));
                embed = std::min(embed, face * (z - p.z));
            }
        }
        printf("sweep %.1f deg, skirt skin shift %.3f mm, embed %.3f mm\n", t * sweepDegrees,
               shift * 1000, embed * 1000);
        require(embed > .0001 && embed < .01, "swept skin misses mounting skirt");
        checkContact(b, start, ix);
    }
}

} // namespace

int main() try {
    Builder b;
    b.vertices.reserve(16000);
    b.indices.reserve(90000);
    b.wings();
    Skin skin(b, b.indices.size());
    size_t start = b.vertices.size(), ix = b.indices.size();
    b.detail = 9;
    b.part = 4;
    b.occlusion = .417f;
    fold(b);
    require(b.detail == 9 && b.part == 4 && b.occlusion == .417f, "builder state");
    size_t count = b.vertices.size() - start, end = b.indices.size(), nt = (end - ix) / 3;
    printf("%zu vertices, %zu triangles, %zu bytes\n", count, nt,
           count * sizeof(Vertex) + 3 * nt * sizeof(uint32_t));
    require(count <= 2850 && nt <= 4000, "immutable mesh budget");
    size_t bad = 0, degen = 0;
    double walkGap = 1;
    for (size_t i = ix; i < end; i += 3) {
        auto v = [&](int j) {
            auto k = b.indices.at(i + j);
            require(k >= start, "non-local fold index");
            return b.vertices.at(k);
        };
        auto a = v(0), c = v(1), d = v(2);
        V3 n = cross(c.point.xyz() - a.point.xyz(), d.point.xyz() - a.point.xyz());
        if (norm2(n) < 1e-20) {
            ++degen;
        }
        if (dot(n, a.normal.xyz() + c.normal.xyz() + d.normal.xyz()) <= 0) {
            if (bad++ < 3) {
                printf("triangle %zu at %.4f, %.4f, %.4f finish %.0f\n", (i - ix) / 3, a.point.x,
                       a.point.y, a.point.z, a.param.w);
            }
        }
        require(a.param.z == c.param.z && c.param.z == d.param.z, "mixed motion");
        require(a.param.w == c.param.w && c.param.w == d.param.w, "mixed coating");
        if (a.point.z > -.56) {
            // The wing walk stripe and its service legend occupy
            // |x| = 2.405..2.4955 m through this part of the wing.
            double x0 = std::abs(a.point.x), x1 = std::abs(c.point.x), x2 = std::abs(d.point.x);
            double left = 2.405 - std::max({x0, x1, x2});
            double right = std::min({x0, x1, x2}) - 2.4955;
            walkGap = std::min(walkGap, std::max(left, right));
        }
    }
    printf("flipped %zu, degenerate %zu\n", bad, degen);
    require(bad == 0 && degen == 0, "winding");
    V3 sum[4]{};
    int number[4]{}, lens[2]{};
    double maxAbove = 0, maxBelow = 0, skirtClearance = -100;
    for (size_t i = start; i < b.vertices.size(); ++i) {
        const auto &v = b.vertices[i];
        V3 p = v.point.xyz(), n = v.normal.xyz();
        require(v.point.w == float(paint) && (v.param.z == 0 || v.param.z == 19) &&
                    v.normal.w > 0 && v.normal.w <= 1,
                "material");
        require(std::abs(norm2(n) - 1) < 1e-6, "normal length");
        require(std::isfinite(norm2(p)) && std::abs(p.x) > 2.0 && std::abs(p.x) < 2.78,
                "fold bounds");
        int face = p.z > -.56 ? 1 : -1;
        double distance = face * (p.z - skin.height(p.x, p.y, face));
        if (face > 0) {
            maxAbove = std::max(maxAbove, distance);
        }
        if (face < 0) {
            maxBelow = std::max(maxBelow, distance);
        }
        if (v.normal.w == .52f && (v.param.w == 0 || (v.param.w == 1 && std::abs(p.x) > 2.55))) {
            skirtClearance = std::max(skirtClearance, distance);
        }
        if (p.z > -.56 && p.x > 0 && v.param.z == 0 && v.param.w == 4 && std::abs(n.y) > .99) {
            int k = 2 * (p.y < .7) + (n.y < 0);
            sum[k] += p;
            number[k]++;
        }
        if (v.param.w == 6) {
            ++lens[p.x > 0];
        }
    }
    printf("upper +%.3f mm, lower +%.3f mm, least skirt embed %.3f mm, red vertices %d/%d\n",
           maxAbove * 1e3, maxBelow * 1e3, -skirtClearance * 1e3, lens[0], lens[1]);
    require(maxAbove < .057 && maxAbove > .025 && maxBelow < .018 && maxBelow > .008,
            "flush fittings");
    require(skirtClearance < -.00001 && skirtClearance > -.01, "skirt floating");
    printf("walkway clearance %.3f mm\n", walkGap * 1000);
    require(walkGap > .002, "fitting covers service markings");
    require(lens[0] > 0 && lens[1] == 2 * lens[0], "master indicator must be starboard only");
    checkLenses(b, start, skin);
    // Recover the common line from both bearing faces. Allow each cap to be
    // tessellated independently. The whole x=2.65 skin must be under it.
    for (int i = 0; i < 4; i++) {
        require(number[i] >= 6, "missing pin head");
        sum[i] = sum[i] / number[i];
    }
    V3 axis = unit(sum[0] - sum[3]);
    double drift = std::max(fly::length(cross(sum[1] - sum[0], axis)),
                            fly::length(cross(sum[2] - sum[0], axis)));
    auto s = wingSection(2.65);
    auto fraction = [&](V3 p) { return (s.leading - p.y) / s.chord(); };
    double f = fraction(.5 * (sum[0] + sum[1])), a = fraction(.5 * (sum[2] + sum[3]));
    double gap = 100;
    for (int i = 1; i < 2000; ++i) {
        double y = s.leading - s.chord() * (i / 2000.);
        double z = sum[0].z + (y - sum[0].y) * axis.z / axis.y;
        gap = std::min(gap, z - skin.height(2.65, y, 1));
    }
    printf("chord fractions %.5f, %.5f, pin drift %.4f um, wing gap %.3f mm\n", f, a, drift * 1e6,
           gap * 1e3);
    require(drift < 1e-6 && std::abs(f - .12) < .002 && std::abs(a - .35) < .002,
            "spar pivot placement");
    require(gap > .003 && gap < .009, "axis clearance");
    checkContact(b, start, ix);
    checkSweep(b, start, ix, skin);
    b.vertices.resize(start);
    b.indices.resize(ix);
    measure(b);
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
