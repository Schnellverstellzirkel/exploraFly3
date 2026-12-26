#include "forces.hpp"
#include <cstdio>
using namespace fly;

double energy(Kinematics k) {
    return k.location.z * gravity + .5 * norm2(k.velocity);
}

int main() {
    double worst = 0, work = 0, boost = 0;
    for (int i = 0; i < 150000; i++) {
        V3 v = {147. * std::sin(.3 * i), 250. * std::cos(i * .31), 290. * std::sin(.95 * i)};
        if (i == 0) {
            v = {};
        }
        Flow f(v);
        double rho = airDensity(i % 8000);
        Polar p = wing(f.alpha, separationAt(f.alpha));
        double dt = 1. / (24. + i % 500);
        auto res = deflect(f, p, rho, dt);
        if (!(norm2(res.body) <= norm2(v) + 1e-10)) {
            return 1;
        }
        V3 lifted = deflect(f, {p.lift, 0}, rho, dt, 0).body;
        auto e = std::abs(length(v) - length(lifted));
        worst = std::max(worst, e);
        Kinematics k = {{491000., -482333., 4212.}, v + zenith * (gravity * .5 * dt)};
        double before = energy(k);
        translate(k, lifted - v, -gravity * zenith, dt);
        work = std::max(work, std::abs(energy(k) - before));
        double omega = pressureFactor(rho) * p.lift * f.section;
        V3 naive = v + cross(east, v) * (omega * dt);
        boost = std::max(boost, length(naive) - length(v));
    }
    printf("Forces · 150k states · Euler lift speed gain %.2f vs %.3g m/s · gravity+lift specific "
           "energy error %.3g J/kg\n",
           boost, worst, work);
    if (!(worst < 5e-13 && work < 2e-10)) {
        return 2;
    }
    Flow straight(north * 90);
    double one = length(deflect(straight, {0, .2}, 1.225, 1).body);
    Flow f = straight;
    for (int i = 0; i < 240; i++) {
        f = Flow(deflect(f, {0, .2}, 1.225, 1. / 240).body);
    }
    if (std::abs(f.speed - one) > 1e-10) {
        return 3;
    }
}
