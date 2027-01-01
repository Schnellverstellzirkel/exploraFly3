#include "traveler_disk.hpp"
#include "approach_track.hpp"
#include "timeline.hpp"
#include "wing.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

using namespace fly;
using traveler::diskLoad;

int main() {
    using namespace std::chrono;
    constexpr int ticks = int(ApproachTrack::length * Timeline::hz);
    ApproachTrack track;
    double minP = 1.e6, maxP = 0, minE = 1, maxE = 0;
    for (int i = 0; i < ticks; i++) {
        auto v = track.sample(i * Timeline::step);
        auto b = v.body();
        double v0 = dot(v.velocity, b.axes.forward);
        auto l = diskLoad(v.radiansPerSecond, v0, airDensity(479.52 + b.centre.z));
        double w = l.torque * v.radiansPerSecond;
        double e = l.thrust * v0 / w;
        minP = std::min(minP, w);
        maxP = std::max(maxP, w);
        minE = std::min(minE, e);
        maxE = std::max(maxE, e);
    }
    std::printf("Track %d samples %.2f-%.2f kW  efficiency %.3f-%.3f\n", ticks, minP * .001,
                maxP * .001, minE, maxE);
    if (minP < 0. || maxP > traveler::ratedPower || minE < .25 || maxE > 1) {
        return 1;
    }

    double least = 1e9, peak = 0;
    constexpr int probes = 1 << 20;
    auto start = steady_clock::now();
    for (int i = 0; i < probes; ++i) {
        double v = 100. * (i & 1023) / 1023, omega = 2800. * (i >> 10) / 1023 * (pi / 30.);
        auto p = diskLoad(omega, v, 1.225);
        // Power supplied by the shaft equals useful work, induced work
        // and dissipation. This holds in the windmilling region too.
        double lost = p.torque * omega - p.thrust * (v + p.induced);
        least = std::min(least, lost);
        peak = std::max(peak, lost);
        if (!std::isfinite(lost) || lost < -.01) {
            return 2;
        }
    }
    auto time = duration<double, std::nano>(steady_clock::now() - start).count();
    std::printf("%d load probes, dissipation %.4f to %.2f W, %.2f ns/probe including checks\n",
                probes, least, peak, time / probes);
    auto hover = diskLoad(2300 * pi / 30, 0., 1.17);
    auto flyby = diskLoad(2020 * pi / 30, 43.2, 1.17);
    auto stopped = diskLoad(0., 43.2, 1.17);
    std::printf("Static %.2f N  2020 rpm at 43.2 m/s %.2f N  stopped %.2f N\n", hover.thrust,
                flyby.thrust, stopped.thrust);
    // Independent dimensional quadrature, see planform.py.
    return std::abs(hover.thrust - 1908.861) > .1 || std::abs(flyby.thrust - 460.028) > .1 ||
           stopped.thrust >= 0.;
}
