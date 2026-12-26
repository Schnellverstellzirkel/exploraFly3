#pragma once
#include "contact.lakes.hpp"
#include "erosion.hpp"
#include "villages_data.hpp"
#include <cassert>
#include <limits>
#include <optional>

namespace fly::village {
// Piecewise linear relief on the same SW to NE diagonal at three nested
// resolutions. Keep a small, short lived local grid for all footing probes.
class GroundPatch {
    static constexpr int pitch = 48;
    static constexpr double scale = 4. / gridStep;
    double z[pitch][pitch];
    int width, height;
    V3 centre;

    double triangle(V3 xy, int step) const {
        int i = int(xy.x) / step * step, j = int(xy.y) / step * step;
        assert(i >= 0 && j >= 0 && i + step <= width && j + step <= height);
        double x = (xy.x - i) / step, y = (xy.y - j) / step;
        double a = z[j][i], b = z[j + step][i + step];
        return x > y ? a + x * (z[j][i + step] - a) + y * (b - z[j][i + step])
                     : a + y * (z[j + step][i] - a) + x * (b - z[j + step][i]);
    }

  public:
    GroundPatch(const Terrain &field, const ContactLakes *lakes, Point p, double radius) {
        double x = (p.x - field.origin.x) / gridStep, y = (p.y - field.origin.y) / gridStep;
        double r = (radius + 3.2) / gridStep;
        int left = int(std::floor(x - r)), bottom = int(std::floor(y - r));
        int right = int(std::floor(x + r)), top = int(std::floor(y + r));
        width = 4 * (right + 1 - left);
        height = 4 * (top + 1 - bottom);
        assert(width < pitch && height < pitch);
        centre = {4. * (x - left), 4. * (y - bottom), 0};
        for (int j = bottom; j <= top; ++j) {
            for (int i = left; i <= right; ++i) {
                auto cell = erosion::detail::read(field, i, j, 0., {});
                if (lakes && i >= 0 && j >= 0 && i + 1 < field.width && j + 1 < field.height) {
                    cell.protectedMask |= lakes->guard(i, j);
                }
                for (int v = 0; v < 4 + (j == top); ++v) {
                    for (int u = 0; u < 4 + (i == right); ++u) {
                        z[(j - bottom) * 4 + v][(i - left) * 4 + u] = cell.sample(u * .25, v * .25);
                    }
                }
            }
        }
    }

    struct Range {
        double low = std::numeric_limits<double>::max();
        double high = -std::numeric_limits<double>::max();

        void add(double h) {
            low = std::min(low, h);
            high = std::max(high, h);
        }
    };

    double contact(V3 offset, int step) const {
        return std::max(0., triangle(centre + offset * scale, step));
    }

    Range bounds(V3 origin, V3 u, V3 v, double halfU, double halfV) const {
        // Extrema of a clipped triangle are at polygon vertices. Those are
        // either inside grid nodes, rectangle corners or edge crossings.
        // Every coarse grid line is also a line in the fine grid.
        Range out;
        auto at = [&](V3 p) {
            out.add(triangle(p, 1));
            out.add(triangle(p, 2));
            out.add(triangle(p, 4));
        };
        auto segment = [&](V3 start, V3 finish) {
            at(start);
            auto cross = [&](double lo, double hi) {
                if (std::abs(hi - lo) < 1.e-10) {
                    return;
                }
                int first = int(std::floor(std::min(lo, hi))) + 1;
                for (int i = first; i < std::max(lo, hi); i++) {
                    at(start + (finish - start) * ((i - lo) / (hi - lo)));
                }
            };
            cross(start.x, finish.x);
            cross(start.y, finish.y);
            cross(start.x - start.y, finish.x - finish.y);
        };
        V3 c = centre + origin * scale;
        V3 a = u * (halfU * scale), b = v * (halfV * scale);
        segment(c - a - b, c + a - b);
        segment(c + a - b, c + a + b);
        segment(c + a + b, c - a + b);
        segment(c - a + b, c - a - b);
        double ex = std::abs(a.x) + std::abs(b.x), ey = std::abs(a.y) + std::abs(b.y);
        for (int j = int(std::ceil(c.y - ey)); j <= c.y + ey; j++) {
            for (int i = int(std::ceil(c.x - ex)); i <= c.x + ex; i++) {
                V3 d{double(i) - c.x, double(j) - c.y, 0};
                if (std::abs(dot(d, u)) <= halfU * scale * norm2(u) &&
                    std::abs(dot(d, v)) <= halfV * scale * norm2(v)) {
                    out.add(z[j][i]);
                }
            }
        }
        out.high = std::max(0., out.high);
        return out;
    }
};

// The fine grid contracts its odd rows and columns. Sample the resulting
// nonuniform intervals and evaluate the erosion surface at their shifted
// vertices. A single contraction per entrance approximates the slowly
// varying camera distance over this 1.43 m span.
class StairStrip {
    const Terrain &field;
    const ContactLakes *lakes;
    std::optional<erosion::detail::Cell> cell;

  public:
    StairStrip(const Terrain &f, const ContactLakes *l) : field(f), lakes(l) {}

    double sample(Point p, double step, double t) {
        double x = (p.x - field.origin.x) / gridStep, y = (p.y - field.origin.y) / gridStep;
        int i = int(x), j = int(y);
        if (!cell || cell->i != i || cell->j != j) {
            cell.emplace(erosion::detail::read(field, i, j, 0., {}));
            if (lakes && i >= 0 && j >= 0 && i + 1 < field.width && j + 1 < field.height) {
                cell->protectedMask |= lakes->guard(i, j);
            }
        }

        struct Span {
            double low, high, f;
        };

        auto interval = [&](double v) {
            double lo = std::floor(v / (2 * step)) * 2 * step;
            double hi = lo + 2 * step, mid = lo + (1. - t) * step;
            return v < mid ? Span{lo, mid, (v - lo) / (mid - lo)}
                           : Span{mid, hi, (v - mid) / (hi - mid)};
        };
        auto u = interval(x - i), v = interval(y - j);
        double a = cell->sample(u.low, v.low), c = cell->sample(u.high, v.high);
        double b = u.f >= v.f ? cell->sample(u.high, v.low) : cell->sample(u.low, v.high);
        return std::max(0., a + (b - a) * std::max(u.f, v.f) + (c - b) * std::min(u.f, v.f));
    }
};

// The same count and landing are shared at every resolution. Only the
// descent and crossfall follow the morph of the relief under the last step.
struct Footing {
    double anchor{}, skirt{}, sill{};
    static constexpr int intervals = int(TreadCurve{}.size() / 2);
    std::array<double, 2 * intervals + 1> descent{}, tilt{};
    int treads = 1;

    uint32_t pack(int level = 0) const {
        auto quant = [](double v, double unit, int lo, int hi) {
            return uint32_t(std::clamp(int(std::lround(v * unit)), lo, hi));
        };
        uint32_t s = uint32_t(std::clamp(int(std::ceil(std::sqrt(skirt) * 4)), 1, 30));
        return (uint32_t(treads - 1) << 29) | (s << 24) |
               ((quant(tilt[level], 64, -32, 31) & 63) << 18) |
               (quant(descent[level], 128, 0, 255) << 10) | (quant(sill, 128, -512, 511) & 1023);
    }

    TreadCurve levels() const {
        TreadCurve result{};
        for (int i = 0; i < 2 * intervals; i++) {
            result[i] = uint16_t((pack(i + 1) >> 10) & 16383);
        }
        return result;
    }

    static uint32_t blend(uint32_t support, const TreadCurve &levels, double ratio) {
        if (ratio <= .75) {
            return support;
        }
        auto at = [&](uint32_t value) { return (support & ~(16383u << 10)) | (value << 10); };
        if (ratio >= 1.9996) {
            return at(levels.back());
        }
        if (ratio >= .9998 && ratio <= 1.5) {
            return at(levels[intervals - 1]);
        }
        double phase =
            (ratio < 1. ? (ratio - .75) / .2498 : 1. + (ratio * .5 - .75) / .2498) * intervals;
        int k = std::clamp(int(phase), 0, 2 * intervals - 1);
        unsigned a = k ? levels[k - 1] : (support >> 10) & 16383, b = levels[k];
        double t = phase - k;
        auto mix = [&](int x, int y) { return uint32_t(int(std::round(x + (y - x) * t))); };
        int ax = int((a >> 8) ^ 32) - 32, bx = int((b >> 8) ^ 32) - 32;
        return at(mix(a & 255, b & 255) | ((mix(ax, bx) & 63) << 8));
    }

    struct Decoded {
        double skirt, sill, descent, tilt;
        int treads;
    };

    static Decoded unpack(uint32_t code) {
        double s = ((code >> 24) & 31) * .25;
        return {s * s, (int((code + 512) & 1023) - 512) / 128., ((code >> 10) & 255) / 128.,
                (int(((code >> 18) + 32) & 63) - 32) / 64., int(code >> 29) + 1};
    }
};

inline Footing footing(const Terrain &field, const ContactLakes *lakes, Point p, V3 u, V3 v,
                       double a, double b, double eave, Use use) {
    GroundPatch patch(field, lakes, p, std::sqrt(a * a + b * b));
    auto walls = patch.bounds({}, u, v, a - .29, b - .29);
    double base = std::max(field.ground(p), walls.high + .9 - eave);
    double low = walls.low;
    double sill = base;
    Footing result;
    bool home = use == Use::home || use == Use::cabin;
    if (home && a >= 2.64 && eave >= 1.97) {
        auto deck = patch.bounds(-v * (b + .36), u, v, 1.28, .69);
        auto stairs = patch.bounds(-v * (b + 1.746), u, v, .716, .697);
        low = std::min({low, deck.low, stairs.low});
        sill = std::clamp(base + .175, deck.high + .085, deck.high + .17);
        constexpr int intervals = Footing::intervals;
        std::array<double, 2 * intervals + 1> front{};
        StairStrip strip(field, lakes);
        for (int level = 0; level <= 2 * intervals; level++) {
            double t = double(level % intervals) / intervals;
            t *= t * (3. - 2. * t);
            auto toe = [&](double x) {
                V3 offset = -v * (b + 2.442) + u * (.715 * x);
                if (level % intervals == 0) {
                    return patch.contact(offset, 1 << (level / intervals));
                }
                return strip.sample(p + offset, level < intervals ? .25 : .5, t);
            };
            auto &tilt = result.tilt[level];
            double left = toe(-1.), right = toe(1.);
            tilt = std::clamp(.5 * (right - left), -.46, .46);
            front[level] = std::max({left + tilt, right - tilt, toe(0.)});
            for (double x : {-.5, .5}) {
                front[level] = std::max(front[level], toe(x) - tilt * x);
            }
            sill = std::max(sill, front[level] + .16);
        }
        double maximum = 0;
        for (int level = 0; level <= 2 * intervals; level++) {
            result.descent[level] = sill - front[level] - .085;
            maximum = std::max(maximum, result.descent[level]);
        }
        result.treads = std::clamp(int(std::round(maximum / .169)), 1, 8);
        base = std::max(base, sill + 1.94 - eave);
    } else if (home) {
        auto threshold = patch.bounds(-v * (b - .29), u, v, .55, .04);
        sill = threshold.high + .06;
    } else {
        // The large vehicle opening meets the lower end of the local
        // crossfall. Its visible threshold follows the terrain clipping.
        auto threshold = patch.bounds(u * (a - .29), u, v, .05, std::min(2.1, (b - .29) * .78));
        sill = std::max(0., threshold.low) - .035;
        low = std::min(low, threshold.low);
    }
    result.anchor = base;
    result.skirt = base - low + 1.25;
    result.sill = sill - base;
    return result;
}
} // namespace fly::village
