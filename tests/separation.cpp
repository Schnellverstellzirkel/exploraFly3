#include "separation.hpp"
#include <cstdio>
using namespace fly;

double alpha(double t) {
    return rad(13. + 10 * std::sin(2 * pi * t));
}

double run(int n, bool moving) {
    const double speed = 65;
    double state = 0, work = 0, up = 0, down = 0;
    for (int i = 0; i < 4 * n; i++) {
        double t = double(i) / n;
        double a = alpha(t), b = alpha(t + 1. / n);
        if (i == 3 * n) {
            up = wing(a, state).lift;
        }
        if (i == 3 * n + n / 2) {
            down = wing(a, state).lift;
        }
        double x = state;
        state = separationStep(state, a, moving ? b : a, speed, 1. / n);
        if (!(state >= 0. && state <= 1.)) {
            return NAN;
        }
        if (i >= 3 * n) {
            work += .5 * (wing(a, x).lift + wing(b, state).lift) * (b - a);
        }
    }
    if (n == 240 && moving) {
        printf("Separation · CL at 13° pull %.4f, release %.4f", up, down);
    }
    return up > down + .1 ? work : NAN;
}

int main() {
    double ref = run(61440, true), simple = run(240, false), next = run(240, true);
    printf(" · hysteresis integral %.7f · error %.5g -> %.5g\n", ref, std::abs(simple - ref),
           std::abs(next - ref));
    if (!(std::abs(next - ref) < .03 * std::abs(simple - ref))) {
        return 1;
    }
    for (double dt : {0., 1e-10, .004, .09, 1., 1e3}) {
        double f = relax(0, 0, 1, dt);
        double g = relax(relax(0, 0, .5, dt * .5), .5, 1, dt * .5);
        if (!(std::abs(f - g) < 1e-12 && f >= 0 && f <= 1)) {
            return 2;
        }
    }
}
