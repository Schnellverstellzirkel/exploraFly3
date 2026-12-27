#include "sky.hpp"
#include "../skycheck/integrate.hpp"
#include <cstdio>
#include <vector>

using namespace fly;

namespace {
struct ReceiverTest {
    V3 n, reference{};
    int group;
    V3 sh{};
};

struct Error {
    double squared{}, total{}, peak{};

    void add(V3 prediction, V3 reference) {
        double absolute = norm2(prediction - reference);
        squared += absolute;
        total += norm2(reference);
        peak = std::max(peak, absolute);
    }

    double fraction() const { return std::sqrt(squared / total); }
};

// Evaluate the packed renderer coefficients. The integral below marches
// every azimuth separately so it does not share the phase approximation.
V3 evaluate(V3 n, SkyTilt terms, V3 horizontal) {
    double x = n.x * terms.horizon.w + n.y * terms.first.w;
    double side = 1. - n.z * n.z;
    V3 light = horizontal * (.5 + .5 * n.z) + terms.horizon.xyz() * side +
               (terms.first.xyz() + terms.slope.xyz() * n.z) * x +
               terms.second.xyz() * (2 * x * x - side);
    double z = n.z;
    light += terms.radial.xyz() * (z * z * side) + terms.bend.xyz() * (x * z * z * z) +
             terms.quad.xyz() * (z * z * (2 * x * x - side));
    return {std::max(0., light.x), std::max(0., light.y), std::max(0., light.z)};
}
} // namespace

int main(int argc, char **) {
    bool holdout = argc > 1;
    Sky sky;
    sky.sun.build();
    sky.scatter.build(sky.sun);
    sky.irradiance.build(sky.sun, sky.scatter);
    Error before[4], sh[4], after[4];
    const int rings = holdout ? 72 : 44, bearings = holdout ? 132 : 84;
    for (double altitude : {.002, 1.24, 6.}) {
        for (double elevation : {1., 5., 17., 33., 52., 72., 89.9}) {
            double heading = rad(holdout ? 330. - elevation : 147.);
            double sunAngle = holdout ? elevation * .87 + 2.6 : elevation;
            double height = holdout ? altitude * .625 + .46 : altitude;
            auto s = orientation(heading, rad(sunAngle)).forward;
            auto frame = sky.frame(Camera{{0, 0, height * 1000}}, 1., Light{s, 1.});
            auto tilt = sky.irradiance.tilt(frame);
            std::vector<ReceiverTest> tests;
            for (double pitch : {-75., -45., -15., 0., 15., 30., 50., 75.}) {
                for (int j = 0; j <= 12; ++j) {
                    V3 n = orientation(heading + (j + (holdout ? .5 : 0.)) * pi / 12,
                                       rad(holdout ? pitch * .86 : pitch))
                               .forward;
                    int group = elevation < 10 ? 3 : pitch < 0 ? 2 : pitch > 0 ? 1 : 0;
                    tests.push_back({n, {}, group});
                }
            }
            for (int i = 0; i < rings; ++i) {
                double mu = (i + .5) / rings;
                double lateral = std::sqrt(1 - mu * mu);
                for (int j = 0; j < bearings; ++j) {
                    double phi = 2 * pi * (j + .5) / bearings;
                    auto ray = V3{std::sin(phi + heading) * lateral,
                                  std::cos(phi + heading) * lateral, mu};
                    auto incoming =
                        skycheck::integrate(skycheck::clear, sky.sun, skycheck::Approx{sky.scatter},
                                            {height, mu, s.z, std::cos(phi)}, holdout ? 88 : 54,
                                            skycheck::Spacing::quadratic);
                    auto incident =
                        hadamard(incoming.total(), skycheck::tint) * (2. / (rings * bearings));
                    for (auto &test : tests) {
                        double muN = dot(ray, test.n);
                        test.reference += incident * std::max(0., muN);
                        // Equivalent kernel when all nine SH coefficients are
                        // projected at full numerical reference resolution.
                        test.sh += incident * (.25 + .5 * muN + (5. / 32.) * (3. * muN * muN - 1.));
                    }
                }
            }
            auto horizontal = frame.ambient.xyz();
            for (auto &test : tests) {
                auto n = test.n;
                before[test.group].add(horizontal * (.5 + .5 * n.z), test.reference);
                sh[test.group].add(test.sh, test.reference);
                after[test.group].add(evaluate(n, tilt, horizontal), test.reference);
            }
        }
    }
    const char *names[]{"walls", "up slopes", "down slopes", "all low sun"};
    bool good = true;
    for (int i = 0; i < 4; ++i) {
        std::printf(
            "%-12s relative L2 %.2f%% -> SH2 %.2f%% -> %.2f%%, absolute peak %.5f -> %.5f\n",
            names[i], 100 * before[i].fraction(), 100 * sh[i].fraction(), 100 * after[i].fraction(),
            std::sqrt(before[i].peak), std::sqrt(after[i].peak));
        good &= after[i].fraction() < before[i].fraction();
    }
    return good ? 0 : 1;
}
