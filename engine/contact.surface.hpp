#pragma once
#include "patches.hpp"

namespace fly::contact {
// The nearest unmorphed patch has a SW-to-NE diagonal in every fine
// square. Reconstruct only the vertices needed for the current contact.
constexpr int cuts = patchCells / patchSide;
static_assert(cuts * patchSide == patchCells);
constexpr double spacing = gridStep / cuts;

struct Cell {
    double sw, se, nw, ne;

    // u and v are distances from this cell's southwest corner in metres.
    double height(double u, double v) const {
        return sw + (u * (u >= v ? se - sw : ne - nw) + v * (u >= v ? ne - se : nw - sw)) / spacing;
    }

    V3 normal(bool lower) const {
        return unit({lower ? sw - se : nw - ne, lower ? se - ne : sw - nw, spacing});
    }
};

// A refinement can supply new fine vertices with an optional allowance
// beyond the four source height extrema for broad-phase use.
struct Linear {
    static constexpr double maxOffset = 0.;

    constexpr double operator()(int, int, double linear) const { return linear; }
};

struct Patch {
    int x, y;
    double z, dx, dy, mixed;

    // Indices x and y denote a source interval, i and j a fine square.
    Patch(const Terrain &field, int u, int v) : x(u * cuts), y(v * cuts) {
        const auto *a = field.values.data() + v * field.width + u;
        constexpr double step = (altitude(1) - altitude(0)) / cuts;
        z = altitude(a[0]);
        dx = (a[1] - a[0]) * step;
        dy = (a[field.width] - a[0]) * step;
        mixed = (a[0] + a[field.width + 1] - a[1] - a[field.width]) * (step / cuts);
    }

    template <class Detail = Linear> Cell cell(int i, int j, const Detail &detail = {}) const {
        double base = z + dx * i + (dy + mixed * i) * j;
        double eastward = dx + mixed * j, northward = dy + mixed * i;
        int u = x + i, v = y + j;
        return {detail(u, v, base), detail(u + 1, v, base + eastward),
                detail(u, v + 1, base + northward),
                detail(u + 1, v + 1, base + eastward + northward + mixed)};
    }
};

// Coordinates are relative to the southwest sample, including on an
// atlas with a translated origin. The sea plane fills the exterior.
template <class Detail> double localGround(const Terrain &field, V3 q, const Detail &detail) {
    if (!(q.x >= 0. && q.y >= 0. && q.x < (field.width - 1) * gridStep &&
          q.y < (field.height - 1) * gridStep)) {
        return 0.;
    }
    int x = int(q.x / spacing), y = int(q.y / spacing);
    auto cell = Patch(field, x / cuts, y / cuts).cell(x % cuts, y % cuts, detail);
    return std::max(0., cell.height(q.x - x * spacing, q.y - y * spacing));
}

template <class Detail = Linear>
double ground(const Terrain &field, Point point, const Detail &detail = {}) {
    return localGround(field, point - field.origin, detail);
}
} // namespace fly::contact
