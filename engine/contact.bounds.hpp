#pragma once
#include "contact.surface.hpp"

namespace fly::contact {
// Bounds in metres relative to the southwest sample, altitude absolute.
// Roundoff allowance below a micrometre throughout a 4×4 atlas.
constexpr double cushion = 1.e-8;

struct Bounds {
    V3 low, high;

    static Bounds sweep(V3 a, V3 b, double radius) {
        return {
            {std::min(a.x, b.x) - radius, std::min(a.y, b.y) - radius, std::min(a.z, b.z) - radius},
            {std::max(a.x, b.x) + radius, std::max(a.y, b.y) + radius,
             std::max(a.z, b.z) + radius}};
    }
};

// Inclusive range of samples containing all intersected cells. Clamp as
// doubles before converting to integers so remote ocean stays inexpensive.
struct Footprint {
    int x0{}, y0{}, x1{}, y1{};

    explicit operator bool() const { return x1 > x0; }

    template <int divisions = 1> static Footprint cover(const Terrain &t, const Bounds &b) {
        constexpr double step = gridStep / divisions;
        double x = (t.width - 1) * gridStep, y = (t.height - 1) * gridStep;
        if (!(b.high.x >= 0. && b.high.y >= 0. && b.low.x < x && b.low.y < y && t.width > 1 &&
              t.height > 1)) {
            return {};
        }
        return {int(std::max(0., b.low.x) / step), int(std::max(0., b.low.y) / step),
                b.high.x >= x ? (t.width - 1) * divisions : int(b.high.x / step) + 1,
                b.high.y >= y ? (t.height - 1) * divisions : int(b.high.y / step) + 1};
    }
};

struct Relief {
    double high{};
    bool flat = true;
};

// Each fine vertex is a convex combination of four survey samples.
// A normal flight step needs only 3–4 source words along each axis.
// Uniform water and flat plateaux need no terrain triangle traversal.
template <class Detail = Linear>
Relief relief(const Terrain &t, const Bounds &b, const Detail &detail = {}) {
    auto range = Footprint::cover(t, b);
    if (!range) {
        return {};
    }
    uint16_t lo = UINT16_MAX, hi = 0;
    for (int y = range.y0; y <= range.y1; ++y) {
        auto row = t.values.data() + t.width * y;
        for (int x = range.x0; x <= range.x1; ++x) {
            lo = std::min(lo, row[x]);
            hi = std::max(hi, row[x]);
        }
    }
    double ceiling = altitude(hi) + detail.maxOffset;
    if (ceiling <= 0.) {
        return {};
    }
    bool uniform = hi == lo && !detail.maxOffset && b.low.x >= 0. && b.low.y >= 0. &&
                   b.high.x < (t.width - 1) * gridStep && b.high.y < (t.height - 1) * gridStep;
    return {ceiling, uniform};
}
} // namespace fly::contact
