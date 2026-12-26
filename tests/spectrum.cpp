#include "spectrum.hpp"
#include <cstdio>
using namespace fly;
using namespace fly::water;

int main() {
    Spectrum sea;
    for (double speed : {3.5, 4.8, 7.}) {
        sea.build({speed, 18000.});
        double ref = 0, refSlope = 0, energy = 0, slope = 0, sampled = 0;
        constexpr int n = 100000;
        double cap = 52. * 2 * pi / lengthScale.back();
        for (int i = 0; i < n; ++i) {
            double k = cap * (i + .5) * (i + .5) / (double(n) * n);
            double dk = 2. * cap * (i + .5) / (double(n) * n);
            double p = sea.density(k) * dk;
            ref += p;
            refSlope += p * k * k;
        }
        for (auto m : sea.energy) {
            energy += m.variance;
            slope += m.slope2;
        }
        for (auto m : sea.modes) {
            sampled += 2. * (double(m.x) * m.x + double(m.y) * m.y);
            if (m.z != std::floor(m.z)) {
                return 1;
            }
        }
        printf("wind %.1f m/s · significant height %.3f m · RMS slope %.4f · energy err %+.4f%% · "
               "slope err %+.4f%%\n",
               speed, 4 * std::sqrt(energy), std::sqrt(slope), 100 * (energy / ref - 1),
               100 * (slope / refSlope - 1));
        if (!(std::abs(sampled / energy - 1) < 1e-6 && std::abs(energy / ref - 1) < .0001 &&
              std::abs(slope / refSlope - 1) < .0001)) {
            return 2;
        }
    }
    return 0;
}
