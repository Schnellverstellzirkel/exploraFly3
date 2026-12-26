#include "wing.hpp"
#include <cstdio>
using namespace fly;

int main() {
    double ratio = 0, peak = 0, jump = 0;
    for (int i = -18000; i <= 18000; i++) {
        double x = rad(.01 * i);
        auto p = wing(x, separationAt(x));
        if (std::abs(x - Wyvern::zero) <= Wyvern::inverted) {
            double opposite = 2 * Wyvern::zero - x;
            auto q = wing(opposite, separationAt(opposite));
            if (std::abs(p.lift + q.lift) > 1e-12 || std::abs(p.drag - q.drag) > 1e-12) {
                return 1;
            }
        }
        if (!(p.drag > 0) || wing(x, 0.).drag <= 0 || wing(x, 1.).drag <= 0) {
            return 2;
        }
        ratio = std::max(ratio, p.lift / p.drag);
        peak = std::max(peak, p.lift);
        auto next = wing(x + rad(.01), separationAt(x + rad(.01)));
        jump = std::max(jump, std::abs(next.lift - p.lift));
    }
    double v = std::sqrt(2 * Wyvern::mass * gravity / (airDensity(0) * Wyvern::area * peak));
    double analytic = .5 / std::sqrt(Wyvern::induced * Wyvern::parasitic);
    printf("Static polar · peak lift %.4f, stall %.2f m/s, best glide %.4f vs %.4f theory, max ΔCL "
           "per .01° %.5f\n",
           peak, v, ratio, analytic, jump);
    if (!(peak > 1.31 && peak < 1.36 && std::abs(v / knot - 115) < .5 &&
          std::abs(ratio - analytic) < 1e-4 && jump < .003)) {
        return 3;
    }
    if (std::abs(airDensity(11000.) - airDensity(11000.0001)) > .0001) {
        return 4;
    }
    if (airDensity(5000) > .74 || airDensity(5000) < .73) {
        return 5;
    }
}
