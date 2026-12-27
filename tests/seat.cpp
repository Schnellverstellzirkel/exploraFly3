#include "cockpit.hpp"
#include "portrait.hpp"
#include "seated.hpp"
#include <chrono>
#include <cstdio>
#include <stdexcept>

using namespace fly;
using namespace fly::wyvern;

namespace {
#include "../shaders/seat_charts.inc"

void require(bool ok, const char *text) {
    if (!ok) {
        throw std::runtime_error(text);
    }
}

// Test the actual combinations of turn, pitch and shoulder translation.
// Retain the rearmost point in every half-millimetre height band. Each
// support bound rounds up so that reducing the sample set cannot hide a hit.
struct Envelope {
    V3 axis;
    double support = -10., lowest = 10.;

    double gap(V3 p) const { return dot(axis, p) - support; }
};

auto headEnvelope(const Builder &pilot) {
    constexpr int divisions = 2000;
    std::array<double, divisions> rear;
    rear.fill(10.);
    double lowest = 10.;
    for (int i = -12; i <= 12; ++i) {
        for (int j = -7; j <= 7; ++j) {
            HeadMotion look(HeadMotion::panStop * i / 12.,
                            (j >= 0 ? HeadMotion::highStop : -HeadMotion::lowStop) * j / 7.);
            auto pose = seated::solve(look);
            for (auto &v : pilot.vertices) {
                if (v.param.z != 6.f) {
                    continue;
                }
                V3 p = pose.onHead(v.point.xyz());
                require(p.z >= 1. && p.z < 2., "head outside seat volume");
                auto &y = rear[int((p.z - 1.) * divisions)];
                y = std::min(y, p.y);
                lowest = std::min(lowest, p.z);
            }
        }
    }
    std::array<Envelope, 91> cap{};
    for (size_t i = 0; i < cap.size(); ++i) {
        auto &e = cap[i];
        e.axis = {0., -std::cos(rad(i)), std::sin(rad(i))};
        e.lowest = lowest;
        for (int k = 0; k < divisions; ++k) {
            if (rear[k] < 10.) {
                V3 p{0., rear[k], 1. + double(k + 1) / divisions};
                e.support = std::max(e.support, dot(p, e.axis));
            }
        }
        require(e.support > 0, "empty head");
    }
    return cap;
}

// Clip the actual triangle, including its height, successively by the
// three edges of a projected glass facet. The height difference is
// affine on each intersection, hence an extremum is at a corner.
struct Polygon {
    std::array<V3, 6> corner;
    size_t count = 3;

    template <class F> void clip(F inside) {
        if (!count) {
            return;
        }
        auto original = corner;
        size_t length = count;
        count = 0;
        V3 a = original[length - 1];
        double d = inside(a);
        for (size_t i = 0; i < length; ++i) {
            V3 b = original[i];
            double e = inside(b);
            if (d * e < 0) {
                corner.at(count++) = a + (b - a) * (d / (d - e));
            }
            if (e >= 0) {
                corner.at(count++) = b;
            }
            a = b;
            d = e;
        }
    }
};

struct Bounds {
    V3 lo, hi;

    Bounds(V3 a, V3 b, V3 c)
        : lo{std::min({a.x, b.x, c.x}), std::min({a.y, b.y, c.y}), std::min({a.z, b.z, c.z})},
          hi{std::max({a.x, b.x, c.x}), std::max({a.y, b.y, c.y}), std::max({a.z, b.z, c.z})} {}
};

struct Pane {
    V3 a, b, c;
    Bounds box{a, b, c};

    void measure(V3 p, V3 q, V3 r, const Bounds &seatBox, double &gap) const {
        if (box.lo.z >= seatBox.hi.z + gap || box.hi.x < seatBox.lo.x || box.lo.x > seatBox.hi.x ||
            box.hi.y < seatBox.lo.y || box.lo.y > seatBox.hi.y) {
            return;
        }
        V3 n = cross(b - a, c - a);
        if (n.z == 0) {
            return;
        }
        Polygon joint{{p, q, r}};
        auto edge = [&](V3 u, V3 v) {
            joint.clip([&](V3 x) { return cross(v - u, x - u).z * n.z; });
        };
        edge(a, b);
        edge(b, c);
        edge(c, a);
        for (size_t i = 0; i < joint.count; ++i) {
            gap = std::min(gap, dot(n, a - joint.corner[i]) / n.z);
        }
    }
};

std::vector<Pane> hoodMesh() {
    Builder glazing;
    glazing.glazing();
    std::vector<Pane> result;
    auto corner = [&](size_t i) { return glazing.vertices[glazing.indices[i]].point; };
    for (size_t i = 0; i < glazing.indices.size(); i += 3) {
        if (corner(i).w == float(glass)) {
            result.push_back({corner(i).xyz(), corner(i + 1).xyz(), corner(i + 2).xyz()});
        }
    }
    return result;
}

// Segment normal to the guards. The keyhole should be open at both
// lobes and the neck, but the same offset must still hit sheet metal.
bool blocked(V3 a, V3 c, V3 d, double y, double z) {
    V3 p{0, y, z};
    double x = cross(c - a, d - a).x;
    if (std::abs(x) < 1.e-12) {
        return false;
    }
    double u = cross(p - a, d - a).x / x, v = cross(c - a, p - a).x / x;
    double at = std::abs(a.x + (c.x - a.x) * u + (d.x - a.x) * v);
    return u >= 0 && v >= 0 && u + v <= 1 && at > .1985 && at < .213;
}

void audit(const Builder &b) {
    Builder pilot;
    pilot.aviator();
    pilot.pilot = pilot.indices.size();
    portrait::personalize(pilot);
    auto cap = headEnvelope(pilot);
    auto hood = hoodMesh();
    double roof = 10, glassGap = 10, headGap = 10, outer = 0, base = 10;
    std::array<std::array<unsigned, 2>, 3> plate{};
    std::array<double, 3> levels{.7615, .7820, .8012};
    size_t handle = 0, heads = 0;
    unsigned charts = 0, seams = 0;
    double contact = -1.;
    bool sealed = false, flange = false;
    for (auto &v : b.vertices) {
        V3 p = v.point.xyz();
        require(norm2(p) < 5.0 && std::abs(norm2(v.normal.xyz()) - 1.) < 1.e-5, "bad vertex");
        require(v.param.z == 0 && v.normal.w == 1, "unexpected seat state");
        require(std::isfinite(v.param.x + v.param.y + v.param.w), "bad chart");
        if (v.point.w == float(seatFrame) && v.param.w == SEAT_GRIP) {
            ++handle;
        }
        auto id = int(v.param.w);
        if (v.point.w == float(leather) && id >= SEAT_DINGHY && id <= SEAT_GUSSET) {
            charts |= 1u << (id - SEAT_DINGHY);
            if (id == SEAT_PAD) {
                contact = std::max(contact, p.y);
                if (std::abs(std::abs(v.param.x) - .0632) < 1.e-6 &&
                    std::abs(std::abs(p.x) - .062) < 1.e-6) {
                    seams |= p.x < 0. ? 1u : 2u;
                }
            }
        }
        if (v.point.w == float(screws)) {
            ++heads;
        }
        auto half = railPoint(p.y).x;
        require(std::abs(p.x) < half, "seat crosses rail");
        double t = .5 + std::asin(p.x / half) / pi;
        roof = std::min(roof, hoodPoint(t, p.y).z - p.z);
        base = std::min(base, p.z);
    }
    require(heads && handle, "missing levers or face handle");
    require(charts == (1u << (SEAT_GUSSET - SEAT_DINGHY + 1)) - 1, "missing seat material");
    require(seams == 3 && contact < -.392 && contact > -.3924, "pad profile or seam mismatch");
    require(b.indices.size() % 3 == 0, "index count");
    int bad = 0;
    for (size_t i = 0; i < b.indices.size(); i += 3) {
        auto &a = b.vertices.at(b.indices[i]), &c = b.vertices.at(b.indices[i + 1]),
             &d = b.vertices.at(b.indices[i + 2]);
        require(a.point.w == c.point.w && a.point.w == d.point.w && a.param.w == c.param.w &&
                    a.param.w == d.param.w,
                "mixed material in triangle");
        auto p = a.point.xyz(), q = c.point.xyz(), r = d.point.xyz();
        auto n = cross(q - p, r - p);
        if (norm2(n) < 1.e-20 || dot(n, a.normal.xyz() + c.normal.xyz() + d.normal.xyz()) <= 0) {
            if (++bad <= 6) {
                std::printf("Winding at %zu: %.6f %.6f %.6f\n", i / 3, p.x, p.y, p.z);
            }
        }
        if (a.point.w == float(leather) && a.param.w >= SEAT_DINGHY && a.param.w <= SEAT_GUSSET) {
            auto uv = c.param.xyz() - a.param.xyz(), vw = d.param.xyz() - a.param.xyz();
            require(std::abs(uv.x * vw.y - uv.y * vw.x) > 1.e-12, "folded or singular seat chart");
        }
        // The airborne screen keeper has a 6.8 mm hole. A vertical
        // meridian through the projecting tab must pass below its rim.
        if (a.point.w == float(seatFrame) && a.param.w == SEAT_EDGE && p.z > 1.59 && p.y > -.421) {
            auto hit = [&](double z) {
                V3 k{.0004, 0., z};
                if (std::abs(n.y) < 1.e-12) {
                    return false;
                }
                double u = cross(k - p, r - p).y / n.y, v = cross(q - p, k - p).y / n.y;
                return u >= 0. && v >= 0. && u + v <= 1.;
            };
            sealed |= hit(1.601);
            flange |= hit(1.606);
        }
        Bounds box{p, q, r};
        for (auto &pane : hood) {
            pane.measure(p, q, r, box, glassGap);
        }
        if (box.lo.z < .824 && box.hi.y > -.280) {
            Polygon console{{p, q, r}};
            console.clip([](V3 v) { return v.y + .280; });
            console.clip([](V3 v) { return .824 - v.z; });
            for (size_t j = 0; j < console.count; ++j) {
                outer = std::max(outer, std::abs(console.corner[j].x));
            }
        }
        double gap = cap[0].lowest - box.hi.z;
        if (gap < headGap) {
            for (auto &e : cap) {
                gap = std::max(gap, std::min({e.gap(p), e.gap(q), e.gap(r)}));
            }
            headGap = std::min(gap, headGap);
        }
        if (a.point.w == float(seatFrame)) {
            for (size_t k = 0; k < levels.size(); ++k) {
                unsigned bit = p.x > 0 ? 1 : 2;
                if (blocked(p, q, r, -.0412, levels[k])) {
                    plate[k][0] |= bit;
                }
                if (blocked(p, q, r, -.0612, levels[k])) {
                    plate[k][1] |= bit;
                }
            }
        }
    }
    size_t bytes = b.indices.size() * sizeof(uint32_t) + b.vertices.size() * sizeof(Vertex);
    std::printf("Mk. 2B | %zu vertices, %zu triangles, %zu bytes, %d invalid faces\n",
                b.vertices.size(), b.indices.size() / 3, bytes, bad);
    std::printf("Minimum gaps in mm | analytic roof %.3f, glass mesh %.3f, head %.3f, console "
                "%.3f, floor %.3f\n",
                1000 * roof, 1000 * glassGap, 1000 * headGap, 1000 * (.221 - outer),
                1000 * (base - .292));
    require(!bad, "inconsistent normals");
    require(!sealed && flange, "screen keeper aperture");
    require(roof > .006 && glassGap > .006 && glassGap < 10 && headGap > .005,
            "head or hood collision");
    require(outer < .221 && std::abs(base - .292) < .00001, "tub clash or unsupported");
    for (auto &p : plate) {
        require(!p[0] && p[1] == 3, "control lock slot");
    }
    require(bytes <= 450 * 1024, "seat mesh budget");
}

void timing(Builder &b) {
    std::array<double, 501> times{};
    auto vertices = b.vertices.data();
    auto indices = b.indices.data();
    for (auto &t : times) {
        b.vertices.clear();
        b.indices.clear();
        auto start = std::chrono::steady_clock::now();
        seatInterior(b);
        t = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start)
                .count();
        require(b.vertices.data() == vertices && b.indices.data() == indices,
                "unexpected reallocation");
    }
    std::sort(times.begin(), times.end());
    std::printf("Append time (501 runs, warmed vectors) in us | p50 %.2f, p95 %.2f, p99 %.2f\n",
                times[250], times[475], times[495]);
}
} // namespace

int main(int argc, char **) try {
    Builder b;
    b.detail = 11;
    seatInterior(b);
    require(b.part == 0 && b.detail == 11 && b.occlusion == 1, "builder leak");
    audit(b);
    if (argc > 1) {
        timing(b);
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "Seat check failed: %s\n", e.what());
    return 1;
}
