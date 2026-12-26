#include "trim.hpp"
#include <cstdio>
using namespace fly;

int main() {
    double worst = 0, naive = 0, peak = 0, jump = 0;
    double rho = airDensity(700), speed = Trim::cruiseSpeed;
    Flow f(north * speed);
    double q = pressureFactor(rho) * speed * speed;
    for (int i = -18000; i <= 18000; i++) {
        double a = rad(i * .01);
        auto up = orientation(0, 0, a).local(zenith);
        Trim t = trim(f, WindAxes(f), up, {}, rho);
        peak = std::max(peak, std::abs(t.normal));
        double g = q * wing(t.alpha, 0).lift + t.thrust * std::sin(t.alpha);
        double baseline = t.normal * gravity + t.thrust * std::sin(t.alpha);
        worst = std::max(worst, std::abs(g - t.normal * gravity));
        naive = std::max(naive, std::abs(baseline - t.normal * gravity));
        if (std::abs(up.z) >= .42 && std::abs(g * up.z - gravity) > 1e-8) {
            return 1;
        }
        jump = std::max(jump, std::abs(bankFactor(std::cos(a + rad(.01))) - bankFactor(up.z)));
        if (trim(f, WindAxes(f), up, {.cruise = false}, rho).thrust != 0) {
            return 2;
        }
    }
    printf("Trim · max neutral %.3f g · max Δn per .01° %.4f · normal acceleration error %.4g -> "
           "%.4g m/s²\n",
           peak, jump, naive, worst);
    return worst < 1e-8 && peak < 2.6 && jump < .002 ? 0 : 3;
}
