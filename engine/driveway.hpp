#pragma once
#include "space.hpp"
#include <algorithm>
#include <array>

namespace fly::village {
// Short, private access over the last few tens of metres. All candidate
// targets already have a path to the public network. Growing only from them
// makes disconnected cycles impossible even when two gates share a yard.
struct Driveway {
    V3 start, facing;
    double radius;

    struct Target {
        V3 point;
        double lower, toll;
        bool shared;
    };

    static constexpr int limit = 16;
    std::array<Target, limit> options{};
    int count{};

    void offer(V3 a, V3 b, bool shared, bool trail) {
        V3 edge = b - a;
        double len2 = norm2(edge);
        if (len2 < .01) {
            return;
        }
        // Share the actual mouth of the yard. A projection onto a public
        // road endpoint would give the opposite house a spurious discount.
        double inset = shared ? std::min(.45, 4.5 / std::sqrt(len2)) : 0.;
        double t = std::clamp(dot(start - a, edge) / len2, inset, 1.-inset);
        V3 point = a + edge * t, v = point - start;
        double d2 = norm2(v);
        if (d2 > (shared ? 38. * 38. : 68. * 68.) || d2 < .16) {
            return;
        }
        // A new road junction costs more than using a drive that's
        // already there. Prefer crossings normal to through traffic.
        double toll =
            shared ? 0. : (trail ? 19. : 9.) + 4. * std::abs(dot(v, edge)) / std::sqrt(d2 * len2);
        double lower = std::sqrt(d2) + toll;
        if (count == limit && lower >= options.back().lower) {
            return;
        }
        int i = 0;
        while (i < count && options[i].lower <= lower) {
            if (norm2(options[i].point - point) < .01) {
                return;
            }
            ++i;
        }
        count = std::min(count + 1, limit);
        for (int j = count - 1; j > i; --j) {
            options[j] = options[j - 1];
        }
        options[i] = {point, lower, toll, shared};
    }

    struct Route {
        double score = 1.e10;
        V3 bend{}, end{};
        bool shared{}, turns{};
    };

    // price is nonnegative additional construction cost, infinite on
    // forbidden ground. The chord bounds all longer connections.
    template <class Price> Route solve(Price price) const {
        Route best;
        for (int i = 0; i < count && options[i].lower < best.score; ++i) {
            auto dest = options[i];
            V3 delta = dest.point - start;
            double distance = length(delta);
            auto attempt = [&](V3 via, bool turns) {
                V3 a = via - start, b = dest.point - via;
                double x = length(a), y = length(b);
                if (x < .3 || (turns && y < 1.)) {
                    return;
                }
                double startCos = dot(facing, a) / x;
                double bendCos = turns ? dot(a, b) / (x * y) : 1.;
                if (startCos < -.24 || bendCos < -.43) {
                    return;
                }
                double cost = x + y + dest.toll + 6. * (1. - startCos) + 3. * (1. - bendCos);
                if (cost >= best.score) {
                    return;
                }
                cost += price(start, via, radius, turns || dest.shared);
                if (turns && cost < best.score) {
                    cost += price(via, dest.point, radius, dest.shared);
                }
                if (cost < best.score) {
                    best = {cost, via, dest.point, dest.shared, turns};
                }
            };
            attempt(dest.point, false);
            if (distance < 3. || dest.lower >= best.score) {
                continue;
            }
            double lead = std::clamp(dot(delta, facing) * .52, 2.4, 8.);
            attempt(start + lead * facing, true);
            // Two alternatives around a rise or the corner of a building.
            V3 mid = start + .5 * delta;
            V3 normal = cross(zenith, delta) * (std::min(8., distance * .38) / distance);
            attempt(mid + normal, true);
            attempt(mid - normal, true);
        }
        return best;
    }
};
} // namespace fly::village
