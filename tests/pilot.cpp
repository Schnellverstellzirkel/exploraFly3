#include "loft.hpp"
#include "portrait.hpp"
#include "aviator.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <numeric>
#include <vector>

namespace {
bool clothLevels() {
    using fly::wyvern::Twill;
    Twill tile;
    constexpr int width = Twill::width;
    if (tile.atlas.size() != 4 * (4 * width * width - 1) / 3) {
        return false;
    }
    size_t i = 0;
    double last = 1;
    for (int n = width; n; n /= 2) {
        double tint = 0, square = 0, energy = 0, gx = 0, gy = 0;
        for (int p = 0; p < n * n; ++p, i += 4) {
            const auto *v = tile.atlas.data() + i;
            double x = (v[0] - 128.) / 127., y = (v[1] - 128.) / 127.;
            gx += x;
            gy += y;
            energy += x * x + y * y;
            tint += v[2] / 128.;
            square += (v[3] - 1.) / 254.;
        }
        double norm = 1. / (n * n);
        if (std::max(std::abs(gx), std::abs(gy)) * norm > .002 ||
            std::abs(tint * norm - 1.) > 1. / 128. || std::abs(square * norm - .1245) > .004 ||
            energy * norm > last + .00001) {
            return false;
        }
        last = energy * norm;
    }
    std::printf("Twill · %zu bytes · %d mip levels, mean colour and slope moments preserved\n",
                tile.atlas.size(), Twill::levels);
    return i == tile.atlas.size() && last < .00001;
}

using fly::cross;
using fly::dot;
using fly::norm2;
using fly::V3;

struct Tri {
    V3 a, b, c, lo, hi;

    Tri(V3 p, V3 q, V3 r) : a(p), b(q), c(r) {
        lo = {std::min({p.x, q.x, r.x}), std::min({p.y, q.y, r.y}), std::min({p.z, q.z, r.z})};
        hi = {std::max({p.x, q.x, r.x}), std::max({p.y, q.y, r.y}), std::max({p.z, q.z, r.z})};
    }
};

double boxGap2(const Tri &u, const Tri &v) {
    double dx = std::max({0., u.lo.x - v.hi.x, v.lo.x - u.hi.x});
    double dy = std::max({0., u.lo.y - v.hi.y, v.lo.y - u.hi.y});
    double dz = std::max({0., u.lo.z - v.hi.z, v.lo.z - u.hi.z});
    return dx * dx + dy * dy + dz * dz;
}

bool segHitsTri(V3 p0, V3 p1, const Tri &t) {
    V3 d = p1 - p0, e1 = t.b - t.a, e2 = t.c - t.a;
    V3 h = cross(d, e2);
    double det = dot(e1, h);
    if (std::abs(det) < 1e-18) {
        return false;
    }
    double inv = 1. / det;
    V3 s = p0 - t.a;
    double u = inv * dot(s, h);
    if (u < -1e-9 || u > 1. + 1e-9) {
        return false;
    }
    V3 q = cross(s, e1);
    double v = inv * dot(d, q);
    if (v < -1e-9 || u + v > 1. + 1e-9) {
        return false;
    }
    double w = inv * dot(e2, q);
    return w >= -1e-9 && w <= 1. + 1e-9;
}

double pointSegDist2(V3 p, V3 a, V3 b) {
    V3 e = b - a;
    double ee = norm2(e);
    double s = ee > 1e-20 ? std::clamp(dot(p - a, e) / ee, 0., 1.) : 0.;
    return norm2(p - a - e * s);
}

double pointTriDist2(V3 p, const Tri &t) {
    V3 n = cross(t.b - t.a, t.c - t.a);
    if (norm2(n) > 1e-20 && dot(cross(t.b - t.a, p - t.a), n) >= 0. &&
        dot(cross(t.c - t.b, p - t.b), n) >= 0. && dot(cross(t.a - t.c, p - t.c), n) >= 0.) {
        double d = dot(p - t.a, n);
        return d * d / norm2(n);
    }
    return std::min(
        {pointSegDist2(p, t.a, t.b), pointSegDist2(p, t.b, t.c), pointSegDist2(p, t.c, t.a)});
}

double segSegDist2(V3 p0, V3 p1, V3 q0, V3 q1) {
    V3 u = p1 - p0, v = q1 - q0, w = p0 - q0;
    double a = norm2(u), b = dot(u, v), c = norm2(v), d = dot(u, w), e = dot(v, w);
    double denom = a * c - b * b;
    double s = 0., t = 0.;
    if (denom > 1e-20) {
        s = std::clamp((b * e - c * d) / denom, 0., 1.);
    }
    t = c > 1e-20 ? (b * s + e) / c : 0.;
    if (t < 0.) {
        t = 0.;
        s = a > 1e-20 ? std::clamp(-d / a, 0., 1.) : 0.;
    } else if (t > 1.) {
        t = 1.;
        s = a > 1e-20 ? std::clamp((b - d) / a, 0., 1.) : 0.;
    }
    return norm2(w + u * s - v * t);
}

bool trisIntersect(const Tri &u, const Tri &v) {
    if (boxGap2(u, v) > 0.) {
        return false;
    }
    return segHitsTri(u.a, u.b, v) || segHitsTri(u.b, u.c, v) || segHitsTri(u.c, u.a, v) ||
           segHitsTri(v.a, v.b, u) || segHitsTri(v.b, v.c, u) || segHitsTri(v.c, v.a, u);
}

double triTriDist2(const Tri &u, const Tri &v) {
    if (trisIntersect(u, v)) {
        return 0.;
    }
    double best = std::min({pointTriDist2(u.a, v), pointTriDist2(u.b, v), pointTriDist2(u.c, v),
                            pointTriDist2(v.a, u), pointTriDist2(v.b, u), pointTriDist2(v.c, u)});
    const V3 ue[3][2]{{u.a, u.b}, {u.b, u.c}, {u.c, u.a}};
    const V3 ve[3][2]{{v.a, v.b}, {v.b, v.c}, {v.c, v.a}};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            best = std::min(best, segSegDist2(ue[i][0], ue[i][1], ve[j][0], ve[j][1]));
        }
    }
    return best;
}

struct PairCheck {
    double gapMm;
    size_t crossings;
};

PairCheck meshPair(const std::vector<Tri> &a, const std::vector<Tri> &b) {
    double best2 = std::numeric_limits<double>::infinity();
    size_t crossCount = 0;
    for (const auto &ta : a) {
        for (const auto &tb : b) {
            if (trisIntersect(ta, tb)) {
                ++crossCount;
                best2 = 0.;
                continue;
            }
            if (boxGap2(ta, tb) >= best2) {
                continue;
            }
            best2 = std::min(best2, triTriDist2(ta, tb));
        }
    }
    return {std::sqrt(best2) * 1e3, crossCount};
}

// Signed clearance (mm, positive outside) to the piecewise-linear rings of
// the control column barrel, head casting, brake lever, and button guard
// from engine/column.cpp.
double stickBarrelGapMm(V3 world) {
    V3 p = (world - V3{0., .145, 1.097}) * 1e3;

    struct Ring {
        double z, rx, ry, cx, cy;
    };

    static constexpr Ring rings[]{{-51, 24, 22, 6, 0}, {-40, 20, 19, 5.5, 0}, {-17, 20, 19, 2.5, 0},
                                  {0, 20, 19, 0, 0},   {32, 19, 19, -5, 2},   {52, 18, 19, -8, 6}};
    if (p.z < rings[0].z || p.z > rings[5].z) {
        return 1e3;
    }
    size_t k = 0;
    while (k + 2 < std::size(rings) && rings[k + 1].z < p.z) {
        ++k;
    }
    double t = (p.z - rings[k].z) / (rings[k + 1].z - rings[k].z);
    double cx = std::lerp(rings[k].cx, rings[k + 1].cx, t);
    double cy = std::lerp(rings[k].cy, rings[k + 1].cy, t);
    double rx = std::lerp(rings[k].rx, rings[k + 1].rx, t);
    double ry = std::lerp(rings[k].ry, rings[k + 1].ry, t);
    double dx = p.x - cx, dy = p.y - cy;
    double q = std::hypot(dx / rx, dy / ry);
    double r = std::hypot(dx, dy);
    return q > 1e-9 ? r * (1. - 1. / q) : -std::min(rx, ry);
}

double stickHardwareGapMm(V3 world) {
    V3 p = (world - V3{0., .145, 1.097}) * 1e3;
    double best = stickBarrelGapMm(world);

    // Asymmetric head casting (superellipse p=4, column.cpp:178-188).
    struct HeadRing {
        double z, rx, ry, cx, cy;
    };

    static constexpr HeadRing head[]{{40, 19, 20, -11, 8},  {44, 21, 23, -11, 8},
                                     {53, 24, 29, -13, 9},  {63, 24, 32, -13, 10},
                                     {79, 24, 31, -13, 10}, {84, 22, 29, -13, 10}};
    if (p.z >= 39. && p.z <= 85.) {
        size_t k = 0;
        while (k + 2 < std::size(head) && head[k + 1].z < p.z) {
            ++k;
        }
        double t = std::clamp((p.z - head[k].z) / (head[k + 1].z - head[k].z), 0., 1.);
        double cx = std::lerp(head[k].cx, head[k + 1].cx, t);
        double cy = std::lerp(head[k].cy, head[k + 1].cy, t);
        double rx = std::lerp(head[k].rx, head[k + 1].rx, t);
        double ry = std::lerp(head[k].ry, head[k + 1].ry, t);
        double dx = p.x - cx, dy = p.y - cy;
        double q4 = std::pow(std::abs(dx) / rx, 4.) + std::pow(std::abs(dy) / ry, 4.);
        double q = std::sqrt(std::sqrt(q4));
        double r = std::hypot(dx, dy);
        double d = q > 1e-9 ? r * (1. - 1. / q) : -std::min(rx, ry);
        double dz = std::max(40. - p.z, p.z - 84.);
        best = std::min(best, dz > 0. ? std::hypot(std::max(0., d), dz) : d);
    }
    // Forward brake lever sweep (column.cpp:168-171, half-width 2.2 x 4.5 mm).
    static constexpr V3 lever[]{{0, 26, -72},   {4, 26, -55}, {2, 22, -32},
                                {-1, 21.5, -9}, {-4, 22, 14}, {-6, 23, 26}};
    if (p.z >= -72. && p.z <= 27.) {
        size_t k = 0;
        while (k + 2 < std::size(lever) && lever[k + 1].z < p.z) {
            ++k;
        }
        double t = std::clamp((p.z - lever[k].z) / (lever[k + 1].z - lever[k].z), 0., 1.);
        V3 c = lever[k] + (lever[k + 1] - lever[k]) * t;
        double ox = std::abs(p.x - c.x) - 2.2;
        double oy = std::abs(p.y - c.y) - 4.5;
        double oz = std::max(-72. - p.z, p.z - 26.);
        double d = (ox > 0. || oy > 0. || oz > 0.) ? std::sqrt(std::max(0., ox) * std::max(0., ox) +
                                                               std::max(0., oy) * std::max(0., oy) +
                                                               std::max(0., oz) * std::max(0., oz))
                                                   : std::max({ox, oy, oz});
        best = std::min(best, d);
    }
    // Lower rim of metal button guard (column.cpp:215-219, wire radius 1.7 mm).
    static constexpr V3 guard[]{{-32, -16, 71}, {-32, -25, 73}, {-27, -27, 79}, {-10, -27, 72},
                                {-5, -27, 62},  {-12, -25, 53}, {-14, -19, 53}};
    for (size_t k = 0; k + 1 < std::size(guard); ++k) {
        best = std::min(best, std::sqrt(pointSegDist2(p, guard[k], guard[k + 1])) - 1.7);
    }
    return best;
}

// Signed clearance (mm, positive outside) to the horizontal throttle barrel,
// flanges, inboard collar, and central vertical stalk (column.cpp:325-347).
double throttleBarrelGapMm(V3 world) {
    V3 p = (world - V3{-.292, .056, 1.002}) * 1e3;

    struct Ring {
        double x, r;
    };

    static constexpr Ring rings[]{{-45, 21}, {-43, 25}, {-39, 26}, {-36, 24}, {-33, 23},
                                  {33, 23},  {36, 24},  {39, 26},  {43, 25},  {45, 21},
                                  {46, 22},  {48, 21},  {56, 16},  {58, 14},  {64, 6}};
    double rho = std::hypot(p.y, p.z);
    if (p.x < -45. || p.x > 64.) {
        double dx = p.x < -45. ? -45. - p.x : p.x - 64.;
        double dr = std::max(0., rho - (p.x < -45. ? 21. : 6.));
        return std::hypot(dx, dr);
    }
    size_t k = 0;
    while (k + 2 < std::size(rings) && rings[k + 1].x < p.x) {
        ++k;
    }
    double t = (p.x - rings[k].x) / (rings[k + 1].x - rings[k].x);
    double r = std::lerp(rings[k].r, rings[k + 1].r, t);
    return rho - r;
}

double throttleHardwareGapMm(V3 world) {
    V3 p = (world - V3{-.292, .056, 1.002}) * 1e3;
    double best = throttleBarrelGapMm(world);
    // Central vertical stalk box: x in [-5, 5], y in [-10, 10], z in [-138, -6] mm.
    double ox = std::abs(p.x) - 5.;
    double oy = std::abs(p.y) - 10.;
    double oz = std::max(-138. - p.z, p.z - (-6.));
    double stalk = (ox > 0. || oy > 0. || oz > 0.) ? std::sqrt(std::max(0., ox) * std::max(0., ox) +
                                                               std::max(0., oy) * std::max(0., oy) +
                                                               std::max(0., oz) * std::max(0., oz))
                                                   : std::max({ox, oy, oz});
    return std::min(best, stalk);
}

bool handAnatomy(const fly::wyvern::Builder &b) {
    bool ok = true;
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 1;
        const float part = left ? 8.5f : 7.5f;
        // Partition digits into connected triangle components by vertex index.
        std::vector<int> parent(b.vertices.size());
        std::iota(parent.begin(), parent.end(), 0);
        auto find = [&](int x) {
            while (parent[x] != x) {
                parent[x] = parent[parent[x]];
                x = parent[x];
            }
            return x;
        };
        auto unite = [&](int x, int y) {
            x = find(x);
            y = find(y);
            if (x != y) {
                parent[x] = y;
            }
        };
        std::vector<size_t> digitTris;
        for (size_t i = 0; i < b.indices.size(); i += 3) {
            const auto &v = b.vertices[b.indices[i]];
            if (v.point.w != float(fly::wyvern::clothing) || v.param.z != part) {
                continue;
            }
            int kit = int(v.param.w + .5f);
            if (kit == 14 || kit == 15) {
                digitTris.push_back(i);
                unite(b.indices[i], b.indices[i + 1]);
                unite(b.indices[i + 1], b.indices[i + 2]);
            }
        }

        struct PartMesh {
            int root, kit;
            std::vector<Tri> tris;
            std::vector<size_t> verts;
            double meanAxis = 0.;
        };

        std::vector<PartMesh> parts;
        for (size_t idx : digitTris) {
            int r = find(b.indices[idx]);
            int kit = int(b.vertices[b.indices[idx]].param.w + .5f);
            auto it = std::find_if(parts.begin(), parts.end(),
                                   [&](const PartMesh &m) { return m.root == r; });
            if (it == parts.end()) {
                parts.push_back({r, kit, {}, {}, 0.});
                it = parts.end() - 1;
            }
            unsigned ia = b.indices[idx], ib = b.indices[idx + 1], ic = b.indices[idx + 2];
            it->tris.emplace_back(b.vertices[ia].point.xyz(), b.vertices[ib].point.xyz(),
                                  b.vertices[ic].point.xyz());
            it->verts.push_back(ia);
            it->verts.push_back(ib);
            it->verts.push_back(ic);
        }
        std::vector<PartMesh> fingers, thumbs;
        for (auto &m : parts) {
            std::sort(m.verts.begin(), m.verts.end());
            m.verts.erase(std::unique(m.verts.begin(), m.verts.end()), m.verts.end());
            for (size_t vi : m.verts) {
                V3 p = b.vertices[vi].point.xyz();
                m.meanAxis += left ? p.x : p.z;
            }
            m.meanAxis /= std::max<size_t>(1, m.verts.size());
            if (m.kit == 14) {
                fingers.push_back(std::move(m));
            } else {
                thumbs.push_back(std::move(m));
            }
        }
        if (fingers.size() != 4 || thumbs.size() != 1) {
            std::printf("Hand %s · expected 4 fingers + 1 thumb, got %zu + %zu\n",
                        left ? "left" : "right", fingers.size(), thumbs.size());
            return false;
        }
        std::sort(fingers.begin(), fingers.end(),
                  [](const PartMesh &a, const PartMesh &c) { return a.meanAxis > c.meanAxis; });

        double minFF = 1e9, minTF = 1e9;
        size_t crossFF = 0, crossTF = 0;
        for (size_t i = 0; i < 4; ++i) {
            for (size_t j = i + 1; j < 4; ++j) {
                auto r = meshPair(fingers[i].tris, fingers[j].tris);
                minFF = std::min(minFF, r.gapMm);
                crossFF += r.crossings;
            }
            auto rt = meshPair(thumbs[0].tris, fingers[i].tris);
            minTF = std::min(minTF, rt.gapMm);
            crossTF += rt.crossings;
        }
        // Check hardware clearance & snug grip on exposed digit surfaces.
        double minHw = 1e9, maxContact = 0., minPalmHw = 1e9;
        auto evalHardware = [&](const PartMesh &m, double minV) {
            double bestBarrel = 1e9;
            for (size_t vi : m.verts) {
                const auto &v = b.vertices[vi];
                if (v.param.y < minV) {
                    continue;
                }
                V3 p = v.point.xyz();
                double hw = left ? throttleHardwareGapMm(p) : stickHardwareGapMm(p);
                double br = left ? throttleBarrelGapMm(p) : stickBarrelGapMm(p);
                minHw = std::min(minHw, hw);
                bestBarrel = std::min(bestBarrel, br);
            }
            maxContact = std::max(maxContact, bestBarrel);
        };
        for (const auto &f : fingers) {
            evalHardware(f, .12);
        }
        evalHardware(thumbs[0], .28);
        for (const auto &v : b.vertices) {
            if (v.point.w == float(fly::wyvern::clothing) && int(v.param.w + .5f) == 13 &&
                v.param.z == part && v.param.y > -.045f) {
                V3 p = v.point.xyz();
                minPalmHw =
                    std::min(minPalmHw, left ? throttleHardwareGapMm(p) : stickHardwareGapMm(p));
            }
        }

        std::printf("Hand %-5s · finger-finger %.2f mm (%zu cross) · thumb-finger %.2f mm (%zu "
                    "cross) · hardware %.2f mm (palm %.2f mm) · grip contact <= %.2f mm\n",
                    left ? "left" : "right", minFF, crossFF, minTF, crossTF, minHw, minPalmHw,
                    maxContact);
        if (crossFF > 0 || crossTF > 0 || minFF < .5 || minTF < 1. || minHw < 0. ||
            minPalmHw < 0. || maxContact > 3.5) {
            ok = false;
        }
    }
    return ok;
}
} // namespace

int main() {
    if (!clothLevels()) {
        return 6;
    }
    using namespace fly;
    using namespace fly::wyvern;
    Builder b;
    auto start = std::chrono::steady_clock::now();
    b.aviator();
    b.pilot = b.indices.size();
    portrait::personalize(b);
    size_t exterior = b.indices.size();
    b.crew();
    double ms =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() * 1e3;
    unsigned bad = 0;
    std::array<std::vector<double>, 4> angles;
    for (size_t i = 0; i < b.indices.size(); i += 3) {
        auto &v = b.vertices.at(b.indices[i]), &s = b.vertices.at(b.indices[i + 1]),
             &t = b.vertices.at(b.indices[i + 2]);
        auto n = cross(s.point.xyz() - v.point.xyz(), t.point.xyz() - v.point.xyz());
        int kit = int(v.param.w);
        if (v.point.w == float(clothing) && (kit == 0 || (kit >= 11 && kit <= 13)) &&
            norm2(n) > 1e-20) {
            n = unit(n);
            for (auto *corner : {&v, &s, &t}) {
                angles[kit == 0 ? 0 : kit - 10].push_back(
                    (180. / pi) * std::acos(std::clamp(dot(n, corner->normal.xyz()), -1., 1.)));
            }
        }
        if (norm2(n) > 1e-20 && dot(n, v.normal.xyz() + s.normal.xyz() + t.normal.xyz()) < 0.) {
            if (bad++ < 8) {
                std::printf(
                    "Inverted part %.0f material %.0f type %.0f xyz %.4f %.4f %.4f uv %.3f %.3f\n",
                    v.param.z, v.point.w, v.param.w, v.point.x, v.point.y, v.point.z, v.param.x,
                    v.param.y);
            }
        }
    }
    V3 lo{9, 9, 9}, hi{-9, -9, -9};
    unsigned eyes = 0, curls = 0;
    for (auto &v : b.vertices) {
        auto p = v.point.xyz();
        if (!(std::abs(norm2(v.normal.xyz()) - 1) < 1e-5 && norm2(p) < 4.)) {
            return 1;
        }
        if (int(v.param.z) == 6 && v.param.z < 6.5f) {
            p = p - eye;
            eyes += v.point.w == float(cornea);
            curls += v.point.w == float(hair);
            lo = {std::min(p.x, lo.x), std::min(p.y, lo.y), std::min(p.z, lo.z)};
            hi = {std::max(p.x, hi.x), std::max(p.y, hi.y), std::max(p.z, hi.z)};
        }
    }
    std::printf("Aviator · %zu vertices · %zu/%zu exterior/interior triangles · %zu bytes · %.2f "
                "ms build · %u inverted\n",
                b.vertices.size(), exterior / 3, (b.indices.size() - exterior) / 3,
                b.vertices.size() * sizeof(Vertex) + b.indices.size() * 4, ms, bad);
    std::printf("Head · %.1f × %.1f × %.1f mm · %u ocular samples · %u fibre samples\n",
                1000 * (hi.x - lo.x), 1000 * (hi.y - lo.y), 1000 * (hi.z - lo.z), eyes, curls);
    if (hi.x - lo.x < .15 || hi.x - lo.x > .27 || lo.y < -.21 || hi.y > .07 || hi.z < .1 ||
        hi.z > .174 || eyes < 48 || !curls || b.headCount > 65535) {
        return 2;
    }
    for (size_t i = 0; i < angles.size(); ++i) {
        auto &a = angles[i];
        if (a.empty()) {
            return 4;
        }
        std::sort(a.begin(), a.end());
        double p95 = a[a.size() * 95 / 100];
        std::printf(
            "Cloth %zu · geometric to vertex normal angle · p50 %.1f° p95 %.1f° max %.1f°\n", i,
            a[a.size() / 2], p95, a.back());
        if (!(p95 < 30. && a.back() < 90.)) {
            return 5;
        }
    }
    if (!handAnatomy(b)) {
        return 7;
    }
    return bad ? 3 : 0;
}
