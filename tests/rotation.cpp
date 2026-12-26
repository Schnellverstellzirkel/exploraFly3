#include "rotation.hpp"
#include <cstdio>
using namespace fly;

int main() {
    double worst = 0;
    for (int h = -180; h <= 180; h += 10) {
        for (int e = -180; e <= 180; e += 9) {
            for (int b = -180; b <= 180; b += 8) {
                Rotation q = attitude(rad(h), rad(e), rad(b));
                Axes a = q.axes();
                Axes r = orientation(rad(h), rad(e), rad(b));
                worst =
                    std::max({worst, length(a.forward - r.forward), length(a.right - r.right),
                              length(a.up - r.up), length(spin(q.vector()) * north - a.forward)});
            }
        }
    }
    if (worst > 1e-13) {
        return 1;
    }
    double dt = 1. / 240;
    Rotation q;
    for (int i = 0; i < 240 * 3600; i++) {
        q = advance(q, east * pi, east * pi, dt);
    }
    double drift = length(q.vector());
    if (drift > 1e-9) {
        return 2;
    }
    V3 a{3.1, -.8, 1.3}, b{3.03, -.74, 1.37};
    Rotation mid = spin((a + b) * (.5 * dt)), test = advance({}, a, b, dt);
    Rotation ref;
    for (int i = 0; i < 4096; i++) {
        V3 omega = a + (b - a) * ((i + .5) / 4096.);
        ref = ref * spin(omega * (dt / 4096.));
    }
    double simple = length((mid.inverse() * ref).vector());
    double corrected = length((test.inverse() * ref).vector());
    printf("Pose · axes %.3g · 1800 loops %.3g rad · simultaneous pitch/roll %.3g -> %.3g rad\n",
           worst, drift, simple, corrected);
    if (!(simple > 1e-9 && corrected < simple * 1e-4)) {
        return 3;
    }
    auto half = interpolate(attitude(rad(179)), attitude(rad(-179)), .5);
    return length(half * north + north) < 1e-12 ? 0 : 4;
}
