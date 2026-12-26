#include "rates.hpp"
#include "rotation.hpp"
#include <cstdio>
using namespace fly;

int main() {
    double worst = 0, naive = 0;
    for (int i = 0; i < 8000; i++) {
        double alpha = .18 * std::sin(.1 * i), beta = .1 * std::cos(.7 * i);
        double speed = 36. + double(i % 123);
        Flow f((spin(-east * alpha) * spin(-zenith * beta) * north) * speed);
        WindAxes w(f);
        double da = std::sin(i * .1), db = std::sin(i * 1.03), dr = std::cos(i * .54) * 2;
        V3 a = w.normal * (i % 73) + w.side * (i % 33 - 16.) - w.along * 7.;
        V3 target = windTurn(f, w, a, dr, da, db);
        V3 simple = cross(w.along, a) / f.speed + north * dr + east * da + zenith * db;
        auto error = [&](V3 omega) {
            constexpr double dt = 1.e-7;
            V3 v = spin(-omega * dt) * (f.body + a * dt);
            Flow next(v);
            return std::max(std::abs((next.alpha - alpha) / dt - da),
                            std::abs((next.beta - beta) / dt - db));
        };
        worst = std::max(worst, error(target));
        naive = std::max(naive, error(simple));
    }
    double v = Trim::cruiseSpeed, rho = airDensity(700), bank = rad(60.);
    Axes flat = orientation(0, 0, bank);
    Flow f(north * v);
    Trim t = trim(f, WindAxes(f), flat.local(zenith), {}, rho);
    Rotation q = attitude(0, 0, bank) * spin(east * t.alpha);
    Flow r(q.inverse() * (north * v));
    auto omega = q * rateCommand(r, WindAxes(r), q.inverse() * zenith, {}, t, rho, 0.);
    double turn = gravity * std::tan(bank) / v;
    printf(
        "Rates · peak incidence/slip rate error %.3g -> %.3g rad/s · bank 60° %.4f vs %.4f °/s\n",
        naive, worst, deg(-omega.z), deg(turn));
    return worst < 1.e-6 && length(omega + zenith * turn) < 1e-8 ? 0 : 1;
}
