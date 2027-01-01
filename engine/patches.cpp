#include "patches.hpp"
#include "resident_bounds.hpp"
#include "resident_pages.hpp"
#include <stdexcept>

namespace fly {
namespace {
constexpr int offset(int level) {
    return (((leaves * leaves) >> (2 * level)) - 1) / 3;
}

constexpr int indexOf(int level, int i, int j) {
    return offset(level) + j * (leaves >> level) + i;
}

inline double sq(double x) {
    return x * x;
}

inline double gap(double a, double lo, double hi) {
    return std::max({lo - a, a - hi, 0.});
}

inline double horizontal2(V3 p, int i, int j, double s) {
    return sq(gap(p.x, i * s, (i + 1) * s)) + sq(gap(p.y, j * s, (j + 1) * s));
}

// Branch and bound over the union of the conservative leaf boxes. Global
// minimum is continuous as the eye moves, including across patch borders.
double closest(const PatchTree &t, V3 p, int level, int i, int j, double best) {
    double span = smallestSpan * (1 << level);
    double d = horizontal2(p, i, j, span);
    if (d >= best) {
        return best;
    }
    auto bounds = t.at(level, i, j);
    d += sq(gap(p.z, altitude(bounds.lo), altitude(bounds.hi)));
    if (d >= best) {
        return best;
    }
    if (level == 0 || (d == 0 && bounds.lo == bounds.hi)) {
        return d;
    }
    int first = (p.x > (i + .5) * span) | (int(p.y > (j + .5) * span) << 1);
    for (int k = 0; k < 4 && best > 0; k++) {
        int quadrant = k ^ first;
        best = closest(t, p, level - 1, 2 * i + (quadrant & 1), 2 * j + (quadrant >> 1), best);
    }
    return best;
}

struct Plane {
    V3 n{};
    double xy{}, z{};

    void set(V3 v) {
        n = v;
        xy = .5 * (std::abs(v.x) + std::abs(v.y));
        z = .5 * std::abs(v.z);
    }
};

// A narrow view through a valley can intersect many slopes behind the
// visible one. Sweep a conservative horizon in world columns. Forward
// distance u follows the dominant horizontal axis. Each ray has fixed
// coordinates v/u and z/u, even when the pilot rolls or offsets the lens.
struct Horizon {
    static constexpr int bins = 48;
    struct Limit {
        double depth, floor;
    } occluder[bins];
    bool east;
    double direction, base, scale, lowest, eye;
    double earliest, peak;

    double along(V3 p) const { return (east ? p.x : p.y) * direction; }
    double across(V3 p) const { return east ? p.y : p.x; }

    bool begin(const Camera &camera, double x, double y) {
        const auto &a = camera.axes;
        east = std::abs(a.forward.x) > std::abs(a.forward.y);
        direction = std::copysign(1., east ? a.forward.x : a.forward.y);
        eye = camera.eye.z;
        base = lowest = 10.;
        double upper = -10.;
        for (double dx : {-x, x}) {
            for (double dy : {-y, y}) {
                const V3 d = a.forward + dx * a.right + dy * a.up;
                double u = along(d);
                if (u < .35) {
                    return false;
                }
                double s = across(d) / u;
                base = std::min(base, s);
                upper = std::max(upper, s);
                lowest = std::min(lowest, d.z / u);
            }
        }
        base -= 1.e-5;
        lowest -= 1.e-5;
        scale = bins / (upper + 1.e-5 - base);
        earliest = 1.e30;
        peak = lowest;
        for (auto &bin : occluder) {
            bin = {0., -10.};
        }
        return true;
    }

    bool hidden(V3 centre, double span, double low, double high, double lateral, double density,
                double far2, double clearance) {
        const double u = along(centre), v = across(centre);
        const double radius = .5 * span + lateral + 1.;
        const double front = u - radius, back = u + radius;
        if (front <= 1.) {
            return false;
        }

        // A 12-bit signed grade residual can move the host by 16 m.
        // Include both ends of a sloped side when projecting the box.
        constexpr double guard = 17.;
        double top = high + guard - eye;
        double edge = top > 0. ? front : back;
        if (front > earliest && top < peak * edge) {
            double sl = (v - radius) / ((v - radius) < 0. ? front : back);
            double sr = (v + radius) / ((v + radius) < 0. ? back : front);
            int start = int(std::clamp((sl - base) * scale, 0., double(bins - 1)));
            int stop = int(std::clamp((sr - base) * scale, 0., double(bins - 1)));
            bool covered = true;
            for (int i = start; i <= stop; ++i) {
                auto b = occluder[i];
                if (b.floor * edge <= top || b.depth >= front) {
                    covered = false;
                    break;
                }
            }
            if (covered) {
                return true;
            }
        }
        // No part of this tile could improve even the bottom of the view.
        double level = low - guard - eye;
        if (low < guard || level <= lowest * (level > 0. ? front : back)) {
            return false;
        }

        // The inverse of lateral slip stays in the source rectangle.
        // A collapsing edge spans at most two vertex intervals. Bound
        // their length at this distance using the parent's split test.
        double step = std::max(2.5, 2. * std::sqrt(std::max(far2, clearance)) / density);
        double inner = .5 * span - (lateral + 2. * step + 1.);
        if (inner <= 0.) {
            return false;
        }

        double slice = level > 0. ? u - inner : u + inner;
        if (eye + slice * lowest < 1.) {
            return false;
        }
        int first =
            int(std::ceil(std::clamp(((v - inner) / slice - base) * scale, 0., double(bins))));
        int last = int(std::clamp(((v + inner) / slice - base) * scale, 0., double(bins)));
        double altitude = level / slice;
        for (int i = first; i < last; i++) {
            if (altitude > occluder[i].floor) {
                occluder[i] = {slice, altitude};
                earliest = std::min(earliest, slice);
                peak = std::max(peak, altitude);
            }
        }
        return false;
    }
};

struct Selector {
    Plane planes[5];
    double density, clearance;
    std::span<Patch> result;
    bool cull;
    double lateral;
    int count{};
    bool full{};
    Horizon *horizon{};

    bool visible(V3 p, double x, double y, double span, Range h) const {
        if (h.hi <= 2048) {
            return false;
        }
        constexpr double radius = 6371000;
        double far2 = sq(std::abs(x + .5 * span - p.x) + .5 * span) +
                      sq(std::abs(y + .5 * span - p.y) + .5 * span);
        if (far2 >= radius * radius &&
            horizontal2(p, int(x / span), int(y / span), span) > sq(400000)) {
            return false;
        }
        double drop = far2 / (radius + std::sqrt(std::max(0., radius * radius - far2)));
        double low = altitude(h.lo) - drop, high = altitude(h.hi);
        V3 centre = {x + span * .5 - p.x, y + span * .5 - p.y, (low + high) * .5 - p.z};
        for (auto &plane : planes) {
            if (dot(centre, plane.n) + (span + lateral * 2.) * plane.xy + (high - low) * plane.z <
                -1.) {
                return false;
            }
        }
        return !horizon || span < 80. ||
               !horizon->hidden(centre, span, low, high, lateral, density, far2, clearance);
    }

    void visit(const PatchTree &tree, V3 p, int level, int i, int j) {
        int cells = patchSide << level;
        double span = gridStep * cells;
        if (cull && !visible(p, i * span, j * span, span, tree.at(level, i, j))) {
            return;
        }
        double step = double(cells) / patchCells;
        double end = step * gridStep * density;
        if (level > 0 && std::max(clearance, horizontal2(p, i, j, span)) < sq(end * .5)) {
            int first = (p.x > (i + .5) * span) | (int(p.y > (j + .5) * span) << 1);
            for (int k = 0; k < 4 && !full; k++) {
                int q = k ^ first;
                visit(tree, p, level - 1, 2 * i + (q & 1), 2 * j + (q >> 1));
            }
        } else {
            if (size_t(count) >= result.size()) {
                full = true;
                return;
            }
            result[count++] = {float(tree.x + i * cells), float(tree.y + j * cells), float(step),
                               float(end)};
        }
    }
};
} // namespace

const Range &PatchTree::at(int level, int i, int j) const {
    return nodes[indexOf(level, i, j)];
}

void PatchTree::build(const Terrain &field, int left, int bottom) {
    x = left;
    y = bottom;
    constexpr size_t count = offset(0) + leaves * leaves;
    if (nodes.size() != count) {
        nodes = resident::zeroGrid<Range>(count);
    }
    resident::bounds::buildLeaves(field, x, y, nodes.data() + offset(0));
    for (int l = 1; l <= rootLevel; ++l) {
        int n = leaves >> l;
        const auto src = nodes.data() + offset(l - 1);
        auto dst = nodes.data() + offset(l);
        for (int j = 0; j < n; ++j) {
            for (int i = 0; i < n; ++i) {
                auto p = src + j * n * 4 + i * 2;
                Range a = p[0];
                a.add(p[1]);
                a.add(p[n * 2]);
                a.add(p[n * 2 + 1]);
                dst[j * n + i] = a;
            }
        }
    }
}

double PatchTree::closest2(V3 p, double best2) const {
    return closest(*this, p, rootLevel, 0, 0, best2);
}

void Tiles::build(const Terrain &field) {
    int cols = field.width / gridSide, rows = field.height / gridSide;
    trees.resize(cols * rows);
    for (int j = 0; j < rows; j++) {
        for (int i = 0; i < cols; i++) {
            trees[j * cols + i].build(field, i * gridSide, j * gridSide);
        }
    }
}

double Tiles::clearance2(const Terrain &field, Point eye) const {
    double best = sq(std::max(0., eye.z));
    for (auto &t : trees) {
        best = t.closest2((eye - field.origin) - V3{t.x * gridStep, t.y * gridStep, 0}, best);
    }
    return best;
}

int Tiles::select(const Terrain &field, const Camera &camera, double aspect, double density,
                  double distance2, std::span<Patch> result, bool cull, MeshLimits *selected,
                  double lateral, bool occlude) const {
    if (!(density >= minDensity && density <= (cull ? maxViewDensity : 320.))) {
        throw std::runtime_error("Terrain density outside supported range");
    }
    Selector s{{}, float(density), distance2, result, cull, lateral};
    auto axes = camera.axes;
    double y = std::tan(camera.verticalFov * .5);
    // A subpixel sample at the screen boundary must survive frustum culling.
    double x = y * aspect * (1 + std::abs(camera.offsetX));
    y *= 1 + std::abs(camera.offsetY);
    s.planes[0].set(axes.forward);
    s.planes[1].set(axes.forward * x + axes.right);
    s.planes[2].set(axes.forward * x - axes.right);
    s.planes[3].set(axes.forward * y + axes.up);
    s.planes[4].set(axes.forward * y - axes.up);
    // A very long grazing view can intersect more patches than fit. Keep
    // the radial morph shared by all tiles, including edge reconstruction.
    // Retry the whole view at a coarser pitch instead of truncating a draw.
    Horizon horizon;
    // Only the primary and rear above-ground partitions use the horizon.
    // The .35 test in begin excludes rays outside this axial chart.
    auto p0 = camera.eye - field.origin;
    auto aboveGround = [&] {
        int i = int(p0.x / smallestSpan), j = int(p0.y / smallestSpan);
        const auto &tree = trees[j / leaves * (field.width / gridSide) + i / leaves];
        return p0.z > altitude(tree.at(0, i % leaves, j % leaves).hi);
    };
    const bool enabled = occlude && cull && density >= 880. && distance2 > sq(25.) &&
                         camera.eye.z > 25. && camera.nearPlane < 1. && p0.x > 25. && p0.y > 25. &&
                         p0.x < field.width * gridStep - 25. &&
                         p0.y < field.height * gridStep - 25. && aboveGround();
    for (;;) {
        s.horizon =
            enabled && s.density >= 880. && horizon.begin(camera, x, y) ? &horizon : nullptr;
        for (auto &t : trees) {
            auto p = camera.eye - field.origin - V3{t.x * gridStep, t.y * gridStep, 0};
            s.visit(t, p, rootLevel, 0, 0);
            if (s.full) {
                break;
            }
        }
        if (!s.full) {
            if (selected) {
                *selected = {float(s.density), float(distance2)};
            }
            return s.count;
        }
        if (!selected || s.density <= minDensity) {
            throw std::runtime_error("Terrain patch buffer full");
        }
        s.density = float(std::max(minDensity, .625 * s.density));
        s.full = false;
        s.count = 0;
    }
}
} // namespace fly
