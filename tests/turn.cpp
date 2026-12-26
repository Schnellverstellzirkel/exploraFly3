#include "flight.hpp"
#include "timeline.hpp"
#include <cstdio>
using namespace fly;

int main() {
    Point origin{490000, -473123, 700};
    constexpr double dt = Timeline::step;
    for (double b : {0., 30., -45., 60., -120., 180.}) {
        double bank = rad(b);
        double rate = gravity * std::tan(bank) / Trim::cruiseSpeed;
        int n =
            std::abs(rate) < .00001 ? 240 * 60 : int(std::round(2 * pi / (dt * std::abs(rate))));
        auto a = launch(origin, 0, 0, bank);
        double worst = 0, slip = 0;
        for (int i = 0; i < n; i++) {
            integrate(a, {}, {}, dt);
            worst = std::max(worst, std::abs(a.location.z - origin.z));
            slip = std::max(slip, std::abs(a.beta));
        }
        V3 v = a.location - origin;
        double t = n * dt;
        V3 path = std::abs(rate) < .00001 ? north * (Trim::cruiseSpeed * t)
                                          : V3{1 - std::cos(rate * t), std::sin(rate * t), 0} *
                                                (Trim::cruiseSpeed / rate);
        printf("Bank %4.0f° · %.1fs · alt %.3fm · path %.3fm · Δv %.5fm/s · slip %.5f°\n", b, t,
               worst, length(v - path), a.speed - Trim::cruiseSpeed, deg(slip));
        if (!(worst < .005 && length(v - path) < .01 && slip < 1e-5 &&
              std::abs(a.speed - Trim::cruiseSpeed) < 1e-5)) {
            return 1;
        }
    }
}
