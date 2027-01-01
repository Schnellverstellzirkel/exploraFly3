#include "contact.cliff.hpp"
#include <limits>

namespace fly {
namespace {
// A neutral restart travels 1,000 m in eight seconds before wind.
// Widen the corridor for drift. The near margin includes a grid cell's
// diagonal and the aircraft radius, including just behind the start.
constexpr double spread = .13;
constexpr double clearance = 90., maximumClimb = rad(5.), climbCredit = .75;

double extension(ContactSurface surface) {
    auto map = contact::cliff::enabled(surface);
    return map ? contact::cliff::reach(*map) : 0.;
}

struct Limits {
    double level = clearance, climbing = clearance, grade{};
};

// Scan survey vertices in a truncated fan. A displaced vertex is bounded
// by its cell's survey extrema. Each scan line reads a contiguous row
// including both bordering samples. No image or temporary grid is built.
Limits corridor(const Terrain &field, Point start, double heading, double ceiling, double pad) {
    // Bound support along both end caps and the oblique side normals.
    double behind = 25. + pad, ahead = 1325. + pad;
    double width = 36. + std::hypot(1., spread) * pad;
    Limits result;
    V3 p = start - field.origin;
    if (field.width < 2 || field.height < 2 || p.x < -1500 || p.y < -1500 ||
        p.x > field.width * gridStep + 1500 || p.y > field.height * gridStep + 1500) {
        return result;
    }
    V3 d{std::sin(heading), std::cos(heading)}, right{d.y, -d.x};
    double nearY = p.y - behind * d.y, farY = p.y + ahead * d.y;
    double nearHalf = std::abs(right.y) * (width - spread * behind);
    double farHalf = std::abs(right.y) * (width + spread * ahead);
    int first = std::max(0, int(std::floor(std::min(nearY - nearHalf, farY - farHalf) / gridStep)));
    int last = std::min(field.height - 1,
                        int(std::ceil(std::max(nearY + nearHalf, farY + farHalf) / gridStep)));
    double slope = climbCredit * std::tan(maximumClimb);
    for (int j = first; j <= last; ++j) {
        double y = j * gridStep - p.y;
        double lo = -p.x, hi = (field.width - 1) * gridStep - p.x;
        auto cut = [&](V3 n, double h) {
            double q = h - n.y * y;
            if (n.x > 0.) {
                hi = std::min(hi, q / n.x);
            } else if (n.x < 0.) {
                lo = std::max(lo, q / n.x);
            } else if (q < 0.) {
                hi = lo - 1.;
            }
        };
        cut(d, ahead);
        cut(-d, behind);
        cut(right - d * spread, width);
        cut(-right - d * spread, width);
        if (lo > hi) {
            continue;
        }
        int i0 = std::max(0, int(std::floor((lo + p.x) / gridStep)));
        int i1 = std::min(field.width - 1, int(std::ceil((hi + p.x) / gridStep)));
        const auto *row = field.values.data() + j * field.width;
        for (int i = i0; i <= i1; ++i) {
            double h = altitude(row[i]) + clearance;
            if (h <= result.climbing && h <= ceiling) {
                continue;
            }
            double s = std::max(0., (i * gridStep - p.x) * d.x + y * d.y - behind);
            result.level = std::max(result.level, h);
            result.climbing = std::max(result.climbing, h - slope * s);
            if (h > ceiling) {
                result.grade = std::max(result.grade, (h - ceiling) / std::max(1., s));
            }
        }
    }
    return result;
}

double headingOf(const Airframe &a) {
    V3 f = a.pose * north;
    if (f.x * f.x + f.y * f.y < 1.e-4) {
        f = a.velocity;
    }
    if (f.x * f.x + f.y * f.y < 1.e-4) {
        V3 r = a.pose * east;
        return std::atan2(-r.y, r.x);
    }
    return std::atan2(f.x, f.y);
}

struct Search {
    const Terrain &field;
    double heading, nominal, ceiling, pad;
    Recovery fallback{{0., 0., std::numeric_limits<double>::infinity()}};

    Recovery trial(Point p, double yaw) const {
        auto z = corridor(field, p, yaw, ceiling, pad);
        p.z = std::max(nominal, z.level);
        if (p.z <= ceiling) {
            return {p, yaw, 0.};
        }
        p.z = std::max(ceiling, z.climbing);
        return {p, yaw, std::min(maximumClimb, std::atan(z.grade / climbCredit))};
    }

    bool find(Point p, Recovery &out) {
        // Try the incoming course first, then equal left and right
        // changes. Break ties in favour of the lower, gentler climb.
        for (int k = 0; k <= 24; ++k) {
            double turn = k * rad(7.5);
            auto best = trial(p, std::remainder(heading + turn, 2 * pi));
            if (k != 0 && k != 24) {
                auto other = trial(p, std::remainder(heading - turn, 2 * pi));
                if (other.point.z < best.point.z ||
                    (other.point.z == best.point.z && other.slope < best.slope)) {
                    best = other;
                }
            }
            if (best.point.z <= ceiling) {
                out = best;
                return true;
            }
            if (best.point.z < fallback.point.z) {
                fallback = best;
            }
        }
        return false;
    }
};
} // namespace

Point safeLaunch(const Terrain &field, Point requested, double bearing, ContactSurface surface) {
    auto h = corridor(field, requested, bearing, std::numeric_limits<double>::infinity(),
                      extension(surface));
    requested.z = std::max(requested.z, h.level);
    return requested;
}

Recovery safeRecovery(const Terrain &field, const Airframe &prior, const Impact &impact,
                      ContactSurface surface) {
    Point site = impact ? impact.point : prior.location;
    double ground = contactHeight(field, site, surface);
    Search search{field, headingOf(prior), ground + 300., ground + 350., extension(surface)};
    Recovery result;
    if (search.find(site, result)) {
        return result;
    }

    // A cliff immediately beside the impact can block every fan.
    // Try metre-scale lateral relocation before raising the restart.
    V3 outward = unit({impact.normal.x, impact.normal.y, 0.}, -orientation(search.heading).forward);
    V3 side = cross(outward, zenith);
    for (V3 d : {outward, side, -side}) {
        Point p = site + d * 64.;
        if (std::abs(contactHeight(field, p, surface) - ground) > 110.) {
            continue;
        }
        if (search.find(p, result)) {
            return result;
        }
    }
    // A closed bowl may genuinely require more than 350 m. Preserve
    // proximity and climb high enough to clear its least elevated rim.
    return search.fallback;
}
} // namespace fly
