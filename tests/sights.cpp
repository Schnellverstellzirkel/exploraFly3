#include "cockpit.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
using namespace fly;
using namespace fly::wyvern;

namespace {
#include "sights_layout.inc"

void require(bool ok, const char *why) {
    if (!ok) {
        fprintf(stderr, "Sight check failed · %s\n", why);
        std::exit(1);
    }
}

// A tiny overlap between adjacent paint quads can replace the last
// digit as the eye moves. Use both glyphs' local axes in the plane.
struct Label {
    V3 c, r, u;

    bool overlaps(const Label &other) const {
        V3 delta = c - other.c;
        if (std::abs(dot(delta, unit(cross(r, u)))) > .00001) {
            return false;
        }
        for (V3 axis : {unit(r), unit(u), unit(other.r), unit(other.u)}) {
            double radius = std::abs(dot(r, axis)) + std::abs(dot(u, axis)) +
                            std::abs(dot(other.r, axis)) + std::abs(dot(other.u, axis));
            if (std::abs(dot(delta, axis)) + .000001 >= radius) {
                return false;
            }
        }
        return true;
    }
};

void checkLabels(const Builder &b) {
    std::vector<Label> labels;
    for (size_t i = 0; i < b.vertices.size(); ++i) {
        if (int(b.vertices[i].point.w) != placard) {
            continue;
        }
        V3 p = b.vertices[i].point.xyz();
        V3 r = (b.vertices.at(i + 1).point.xyz() - p) * .5;
        V3 u = (b.vertices.at(i + 2).point.xyz() - p) * .5;
        Label label{p + r + u, r, u};
        for (auto &other : labels) {
            require(!label.overlaps(other), "overlapping engraving");
        }
        labels.push_back(label);
        i += 3;
    }
    require(labels.size() >= 20, "engraved scale");
}

// Closest positive intersection, including boundary edges and both faces.
double ray(const Builder &b, size_t begin, size_t end, V3 p, V3 d, int *finish = nullptr) {
    double nearest = 100;
    for (size_t i = begin; i < end; i += 3) {
        V3 a = b.vertices[b.indices[i]].point.xyz();
        V3 u = b.vertices[b.indices[i + 1]].point.xyz() - a;
        V3 v = b.vertices[b.indices[i + 2]].point.xyz() - a;
        V3 h = cross(d, v);
        double det = dot(u, h);
        if (std::abs(det) < 1.e-14) {
            continue;
        }
        V3 q = p - a;
        double x = dot(q, h) / det;
        if (x < -1.e-8 || x > 1 + 1.e-8) {
            continue;
        }
        V3 k = cross(q, u);
        double y = dot(k, d) / det;
        double t = dot(k, v) / det;
        if (y >= -1.e-8 && x + y <= 1 + 1.e-8 && t > 0 && t < nearest) {
            nearest = t;
            if (finish) {
                *finish = int(b.vertices[b.indices[i]].point.w);
            }
        }
    }
    return nearest;
}

// Where do reflections actually come from? Sample the aperture from
// three lateral eye positions, then intersect the entire opaque model.
void reflectedSources(const Builder &b, size_t opaque) {
    auto corner = [&](int i) { return b.vertices[b.indices[opaque + i]].point.xyz(); };
    V3 base = corner(0), dx = corner(5) - base, dy = corner(1) - base;
    V3 normal = unit(cross(dy, dx));
    int total = 0, hardware = 0, polished = 0, mismatch = 0, missed = 0, outside = 0;
    for (double offset : {-.025, 0., .025}) {
        V3 p = eye + east * offset;
        for (int j = 0; j < 16; ++j) {
            for (int i = 0; i < 32; ++i) {
                V3 sample = base + dx * ((i + .5) / 32.) + dy * ((j + .5) / 16.);
                V3 fromEye = unit(sample - p);
                if (ray(b, 0, opaque, p, fromEye) < fly::length(sample - p)) {
                    continue;
                }
                V3 reflected = fromEye - normal * (2 * dot(fromEye, normal));
                int finish = -1;
                double distance = ray(b, 0, opaque, sample, reflected, &finish);
                ++total;
                hardware += distance < .12;
                bool curvedLens = finish == reflector && (sample + reflected * distance).y < .602;
                polished += curvedLens;
                V3 hit = sample + reflected * ((sightLensZ - sample.z) / reflected.z);
                bool deck =
                    std::abs(hit.x) <= sightHalfWidth && hit.y >= sightRear && hit.y <= sightFront;
                missed += distance < .12 && !deck;
                outside += distance >= .12 && deck;
                double x = std::abs(hit.x) - sightLensX, y = hit.y - sightLensY;
                mismatch += curvedLens != (x * x + y * y <= sightLensRadius * sightLensRadius);
            }
        }
    }
    printf("Reflections · %d clear aperture samples · %d strike hardware · %d strike lenses "
           "· %d lens mismatches · %d deck misses · %d false hits\n",
           total, hardware, polished, mismatch, missed, outside);
    require(total > 1000 && polished > total / 3 && mismatch * 50 < total,
            "lens and plate alignment");
}

// Estimate early depth updates for the nominal view independently of GPU
// timing. Use one sample at the pixel centre, no subpixel quantisation or
// helper lanes. This counts accepted samples, not shader invocations.
void updates(const Builder &b, size_t opaque) {
    constexpr int width = 1920, height = 1080;
    std::vector<float> depth(width * height);
    Axes camera = orientation(0, rad(-6.5));
    double focal = (height * .5) / std::tan(rad(65.) * .5);
    auto point = [&](size_t i) {
        V3 p = camera.local(b.vertices[b.indices[i]].point.xyz() - eye);
        return V3{width * .5 + focal * p.x / p.y, height * .5 + focal * p.z / p.y, 1. / p.y};
    };
    auto area = [](V3 p, V3 q) { return p.x * q.y - p.y * q.x; };
    int total = 0, visible = 0;
    for (size_t i = 0; i < opaque; i += 3) {
        V3 a = point(i), c = point(i + 1), d = point(i + 2);
        V3 u = c - a, v = d - a;
        double den = area(u, v);
        if (den <= 0.) {
            continue;
        }
        int x0 = std::max(0, int(std::min({a.x, c.x, d.x})));
        int x1 = std::min(width - 1, int(std::max({a.x, c.x, d.x})));
        int y0 = std::max(0, int(std::min({a.y, c.y, d.y})));
        int y1 = std::min(height - 1, int(std::max({a.y, c.y, d.y})));
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                V3 p = V3{x + .5, y + .5, 0} - a;
                double r = area(p, v) / den, s = area(u, p) / den;
                if (r < 0 || s < 0 || r + s > 1.) {
                    continue;
                }
                float &prior = depth[y * width + x];
                float z = float(a.z + u.z * r + v.z * s);
                if (z > prior) {
                    visible += prior == 0;
                    prior = z;
                    ++total;
                }
            }
        }
    }
    require(visible > 0, "projected pilot view");
    printf("Single-sample estimate · %d opaque pixels · %d updates · %.3fx\n", visible, total,
           double(total) / visible);
}

void profile(Builder &b) {
    using Clock = std::chrono::steady_clock;
    auto vertexStorage = b.vertices.data();
    auto indexStorage = b.indices.data();
    std::array<double, 512> us;
    for (double &elapsed : us) {
        b.vertices.clear();
        b.indices.clear();
        auto start = Clock::now();
        sights(b);
        sightsGlass(b);
        elapsed = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
        require(vertexStorage == b.vertices.data() && indexStorage == b.indices.data(),
                "unexpected growth on warmed build");
    }
    std::sort(us.begin(), us.end());
    printf("Static construction · %zu builds · median %.2f µs · p95 %.2f µs · p99 %.2f µs\n",
           us.size(), us[us.size() / 2], us[us.size() * 95 / 100], us[us.size() * 99 / 100]);
}
} // namespace

int main() {
    Builder sight;
    sight.detail = 7;
    sights(sight);
    size_t opaque = sight.indices.size();
    require(sight.detail == 7 && sight.occlusion == 1 && sight.part == 0, "opaque state");
    sightsGlass(sight);
    require(sight.detail == 7 && sight.occlusion == 1 && sight.part == 0, "glass state");
    require(opaque > 0 && opaque % 3 == 0 && sight.indices.size() == opaque + 6, "one clear quad");
    V3 lo{9, 9, 9}, hi{-9, -9, -9};
    for (const auto &v : sight.vertices) {
        V3 p = v.point.xyz();
        require(std::isfinite(norm2(p)) && std::abs(norm2(v.normal.xyz()) - 1) < 1.e-5,
                "position or normal");
        require(v.normal.w >= 0 && v.normal.w <= 1 && v.param.z == 0 &&
                    std::isfinite(v.param.x + v.param.y + v.param.w),
                "vertex attributes");
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }
    size_t bytes = sizeof(Vertex) * sight.vertices.size() + sizeof(uint32_t) * sight.indices.size();
    printf("Sight · %zu vertices · %zu triangles · %zu B · %.2f × %.2f × %.2f mm\n",
           sight.vertices.size(), sight.indices.size() / 3, bytes, 1000 * (hi.x - lo.x),
           1000 * (hi.y - lo.y), 1000 * (hi.z - lo.z));
    require(hi.x < .110 && lo.x > -.110 && lo.y > .48 && hi.y < .72 && lo.z > 1.22 && hi.z < 1.5,
            "coaming envelope");
    size_t reversed = 0;
    for (size_t i = 0; i < sight.indices.size(); i += 3) {
        const Vertex &a = sight.vertices.at(sight.indices.at(i));
        const Vertex &b = sight.vertices.at(sight.indices.at(i + 1));
        const Vertex &c = sight.vertices.at(sight.indices.at(i + 2));
        require(a.point.w == b.point.w && a.point.w == c.point.w && a.param.w == b.param.w &&
                    a.param.w == c.param.w,
                "mixed attributes");
        require((int(a.point.w) == glass) == (i >= opaque), "draw separation");
        auto n = cross(b.point.xyz() - a.point.xyz(), c.point.xyz() - a.point.xyz());
        require(norm2(n) > 1.e-20, "degenerate triangle");
        if (dot(n, a.normal.xyz() + b.normal.xyz() + c.normal.xyz()) <= 0.) {
            ++reversed;
        }
        if (i >= opaque) {
            require(dot(unit(n), unit(north + zenith)) > .999999 && a.param.w == 1,
                    "outward optical normal and glass detail");
        }
    }
    require(reversed == 0, "incorrect winding");
    checkLabels(sight);
    Builder windows;
    windows.glazing();
    double clear = 100.;
    for (const auto &v : sight.vertices) {
        V3 p = v.point.xyz();
        double h = ray(windows, 0, windows.indices.size(), p, zenith);
        require(h < 1., "outside windscreen");
        clear = std::min(clear, h);
    }
    require(clear > .010, "roof clearance");
    int count = 0;
    for (int j = -4; j <= 4; ++j) {
        for (int i = -8; i <= 8; ++i) {
            V3 d = orientation(rad(i * .25), rad(-6.5 + j * .25)).forward;
            require(ray(sight, 0, opaque, eye, d) == 100., "occluded forward view");
            require(ray(sight, opaque, sight.indices.size(), eye, d) < 1., "plate alignment");
            ++count;
        }
    }
    printf("Vertical windscreen clearance at vertices %.2f mm · %d clear cockpit rays\n",
           clear * 1000, count);
    reflectedSources(sight, opaque);
    updates(sight, opaque);
    profile(sight);
}
