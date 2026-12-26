#include "trim.hpp"
#include <cstdio>
using namespace fly;

int main() {
    double worst = 0, inverse = 0, excess = 0;
    for (double rho : {1.225, airDensity(11000.), airDensity(3000.)}) {
        for (int i = 0; i < 630; i++) {
            double speed = i * .5;
            Python prop(speed, rho);
            if (prop.output(0) != 0 || prop.throttle(-1.) != 0 ||
                prop.throttle(prop.output(1.) * 2) < .999999) {
                return 1;
            }
            double previous = 0;
            for (int j = 0; j <= 250; j++) {
                double power = j == 0 ? 1.e-10 : double(j) / 250;
                double u = prop.induced(power);
                double force = prop.output(power) * Wyvern::mass;
                double flow = speed + u;
                double thrust = 2 * rho * Python::area * u * flow;
                double shaft = Python::shaft * rho / 1.225 * power;
                double jet = Python::jet * rho / 1.225 * power;
                if (!(force > previous && u > 0 && thrust > 0)) {
                    return 2;
                }
                previous = force;
                worst = std::max(worst, std::abs(thrust * flow / shaft - 1));
                excess = std::max(excess, std::abs(force - thrust - jet));
                inverse = std::max(inverse, std::abs(prop.throttle(force / Wyvern::mass) - power));
            }
        }
    }
    printf("Python · static %.2f kN · peak work error %.3g · thrust error %.3g N · inverse %.3g\n",
           Python(0, 1.225).output(1) * Wyvern::mass * .001, worst, excess, inverse);
    if (!(worst < 5.e-12 && inverse < 5.e-12 && excess < 1.e-7)) {
        return 3;
    }
    // At nominal sea-level top speed both axial and normal forces should balance.
    double speed = Trim::surgeSpeed;
    Flow f(north * speed);
    Trim t = trim(f, WindAxes(f), zenith, {.boost = 1.}, 1.225);
    double q = pressureFactor(1.225) * speed * speed;
    auto p = wing(t.alpha, separationAt(t.alpha));
    double axial = t.thrust * std::cos(t.alpha) - p.drag * q;
    double normal = t.thrust * std::sin(t.alpha) + p.lift * q - gravity;
    printf("Full power · %.1f mph · acceleration along %.4g, normal %.4g m/s²\n", speed / .44704,
           axial, normal);
    return std::abs(axial) + std::abs(normal) < 1.e-6 ? 0 : 4;
}
