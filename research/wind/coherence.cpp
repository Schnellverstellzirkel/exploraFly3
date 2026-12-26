// Independent two-point check. Only the public wind sampler is called.
#include "wind.hpp"
#include <cstdio>

using namespace fly;

namespace {
// Covariance of a uniform distribution of transverse plane waves.
// Integrate the longitudinal and transverse correlations in log k,
// then apply the same shear and principal scales as the physical model.
V3 reference(V3 separation) {
    constexpr double u = 2.39, v = 1.92 / u, shear = -1 / (u * u);
    const double w = std::sqrt(1.25 * 1.25 / (u * u) - shear * shear);
    V3 r{separation.x, separation.y / v, (separation.z - shear * separation.x) / w};
    double l = length(r);
    double longitudinal = 0, transverse = 0, total = 0;
    for (int i = 0; i < 2048; ++i) {
        double wave = 1600. * std::pow(14. / 1600., (i + .5) / 2048.);
        double k = 2 * pi / wave, q = 65. * k, x = k * l;
        double power = std::pow(q, 5) / std::pow(1. + q * q, 17. / 6.) * std::exp(-7. * k * k);
        double cl = 3 * (std::sin(x) - x * std::cos(x)) / (x * x * x);
        longitudinal += power * cl;
        transverse += power * (1.5 * std::sin(x) / x - .5 * cl);
        total += power;
    }
    V3 axis{r.x / l, r.y / l, separation.z / (l * (1.25 / u))};
    return V3{1, 1, 1} * (transverse / total) +
           hadamard(axis, axis) * ((longitudinal - transverse) / total);
}

V3 measurement(V3 r) {
    Wind w;
    w.breeze.direction = east;
    Terrain sea;
    V3 covariance{}, energy{};
    uint32_t seed = 231;
    auto random = [&] {
        seed = 1664525u * seed + 1013904223u;
        return (seed + .5) / 4294967296.;
    };
    for (int i = 0; i < 16384; ++i) {
        Point p{2000000. * random() - 1000000., 2000000. * random() - 1000000., 10.};
        double time = 20000. * random();
        V3 a = w.sample(sea, p, time) - east * w.breeze.speed;
        V3 b = w.sample(sea, p + r, time) - east * w.breeze.speed;
        covariance += hadamard(a, b);
        energy += (hadamard(a, a) + hadamard(b, b)) * .5;
    }
    return {covariance.x / energy.x, covariance.y / energy.y, covariance.z / energy.z};
}
} // namespace

int main() {
    double sum = 0;
    int count = 0;
    for (double distance : {1., 3., 7., 13., 26., 52., 100., 200., 400., 800.}) {
        double e = 0;
        V3 a, b;
        for (double direction : {0., 30., 60., 90.}) {
            V3 r = orientation(rad(direction)).forward * distance;
            a = measurement(r);
            b = reference(r);
            e += norm2(a - b);
        }
        sum += e;
        count += 12;
        std::printf("%5.0f m · normalized covariance rms %.3f · along %.3f,%.3f,%.3f target "
                    "%.3f,%.3f,%.3f\n",
                    distance, std::sqrt(e / 12), a.x, a.y, a.z, b.x, b.y, b.z);
    }
    std::printf("Overall covariance rms %.4f\n", std::sqrt(sum / count));
}
