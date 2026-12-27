#include "joint.hpp"
#include <cstdio>

int main() {
    using namespace fly;
    using namespace fly::joint;
    static const Charts chart;
    double err = 0., largest = 0., past = 0.;
    constexpr int n = 100000;
    for (int i = 0; i < n; ++i) {
        V3 p{sin(i * 1.235) * 4e4, cos(i * .351) * 4e4, -15. + i * .026};
        V3 g = V3{1.04, .214, .061} * ((i % 97) / 96.);
        V3 w = move(chart, p, g);
        if (!std::isfinite(w.x + w.y) || w.z != p.z) {
            return 1;
        }
        err = std::max(err, length(move(chart, w, g, true) - p));
        largest = std::max(largest, length(w - p));
        // A wall that recedes towards the rock by 0.1 m per metre up.
        // Test the sign of a vertical section in a horizontal chart.
        V3 lower = move(chart, p + V3{-.025, 0., -.25}, g);
        past += w.x < lower.x;
        V3 r = p;
        r.x += side;
        r.y -= side;
        if (std::abs(chart.sample(r.x, r.y, i % 2) - chart.sample(p.x, p.y, i % 2)) > 1.e-9) {
            return 1;
        }
    }
    printf("Across %d fixed-gain pairs, max round trip %.4g m, max slip %.4g m, "
           "inverted x profile %.2f%%\n",
           n, err, largest, 100. * past / n);
    return err > 1.e-8 || largest > 8. || past == 0.;
}
