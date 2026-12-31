#pragma once
#include "contact.detail.hpp"
#include "contact.wedge.hpp"
#include "shoreflora_chart.hpp"

namespace fly::shore {
inline const Chart *chartFor(ContactSurface surface) {
    return surface.detailed && surface.lakes ? surface.lakes->shoreline.get() : nullptr;
}

// Work in metres about a nearby origin. These are precisely the
// fourteen clip planes and the orthonormal frame of the shadow caster.
struct Solid {
    const F4 *planes;
    V3 centre;
    Axes axes;
    double width;

    Solid(const Chart &chart, const Block &block)
        : planes(chart.mesh.planes.data() + shapePlanes * block.variant()),
          centre(block.root()), axes(block.axes()), width(block.diameter()) {}

    V3 local(V3 p) const { return axes.local(p - centre); }

    double side(int i, V3 p) const {
        return dot(planes[i].xyz(), p) - planes[i].w * width;
    }

    // Highest point of this convex piece at the requested XY.
    double ceiling(V3 p) const {
        V3 a = axes.local({p.x - centre.x, p.y - centre.y, 0.});
        V3 z = axes.local(zenith);
        double lo = -width, hi = width;
        for (int i = 0; i < shapePlanes; ++i) {
            double b = dot(z, planes[i].xyz()), d = side(i, a);
            if (b > 0.) {
                hi = std::min(hi, -d / b);
            } else if (b < 0.) {
                lo = std::max(lo, -d / b);
            } else if (d > 0.) {
                return 0.;
            }
            if (lo > hi) {
                return 0.;
            }
        }
        return centre.z + hi;
    }

    // Clip the target-eye line against each upward face's projected
    // polygon. Height is affine on the surviving interval, so the
    // maximum required eye lift occurs at one of the endpoints.
    double camera(V3 target, V3 eye, double margin, double start) const {
        V3 a = local(target), d = axes.local(eye - target);
        auto z = axes.local(zenith);
        double lift = 0.;
        for (int i = 0; i < shapePlanes; ++i) {
            V3 n = planes[i].xyz();
            double nz = dot(z, n);
            if (nz <= 1.e-10) {
                continue;
            }
            double offset = -side(i, a) / nz;
            double slope = -dot(d, n) / nz;
            V3 p = a + z * offset, v = d + z * slope;
            contact::Interval t;
            bool valid = true;
            for (int j = 0; j < shapePlanes; ++j) {
                if (i != j && !t.clip(side(j, p) - contact::cushion, dot(v, planes[j].xyz()))) {
                    valid = false;
                    break;
                }
            }
            if (valid) {
                for (double u : {t.low, t.high}) {
                    if (u > 0.) {
                        double gap = target.z + offset + margin - start;
                        lift = std::max(lift, gap / u + slope + start - target.z);
                    }
                }
            }
        }
        return lift;
    }
};

template <class Visit> void nearby(const Chart &chart, contact::Bounds box, Visit visit) {
    V3 radius{blockRadius, blockRadius, 0.};
    chart.query(box.low - radius, box.high + radius, [&](Bank, std::span<const Block> values) {
        for (auto &b : values) {
            V3 p = b.root();
            double r = .76 * b.diameter();
            if (p.z + r >= box.low.z && p.z - r <= box.high.z && p.x + r >= box.low.x &&
                p.x - r <= box.high.x && p.y + r >= box.low.y && p.y - r <= box.high.y) {
                visit(b, Solid(chart, b));
            }
        }
    });
}

inline double height(const Chart &chart, V3 p) {
    double high = 0.;
    nearby(chart, {{p.x, p.y, 0.}, {p.x, p.y, 4000.}},
           [&](const Block &, const Solid &rock) { high = std::max(high, rock.ceiling(p)); });
    return high;
}

inline double camera(const Chart &chart, V3 target, V3 eye, double margin) {
    auto box = contact::Bounds::sweep(target, eye, margin);
    // A ray may also lie completely below an overhanging shelf.
    box.high.z = 4000.;
    double lift = 0., start = 0.;
    bool first = true;
    nearby(chart, box, [&](const Block &, const Solid &rock) {
        if (first) {
            start = std::max(target.z, height(chart, target) + margin + contact::cushion);
            first = false;
        }
        lift = std::max(lift, rock.camera(target, eye, margin, start));
    });
    return lift;
}
} // namespace fly::shore
