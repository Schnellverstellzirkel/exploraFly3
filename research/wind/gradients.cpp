#include "wind.hpp"
#include <cstdio>

using namespace fly;

namespace {
struct Distribution {
    std::vector<double> samples;
    double sum2{};

    void add(double speed) {
        samples.push_back(speed);
        sum2 += speed * speed;
    }

    void print(const char *label) {
        std::sort(samples.begin(), samples.end());
        auto n = samples.size();
        std::printf("  %-11s RMS %.3f  p99 %.3f  p99.9 %.3f  worst %.3f\n", label,
                    std::sqrt(sum2 / n), samples[n * 99 / 100], samples[n * 999 / 1000],
                    samples.back());
    }
};
} // namespace

int main(int argc, char **) {
    Wind w;
    if (argc == 1) {
        w.sun = -zenith;
        w.turbulence = 0.;
    }
    V3 step = w.breeze.direction * .52; // 124.8 m/s at 240 Hz
    for (auto asset : {"assets/olden.efh", "assets/fjord.efh"}) {
        Terrain t;
        t.load({&asset, 1}, 1);
        std::puts(asset);
        for (double h : {5., 15., 50., 140., 500., 1500.}) {
            Distribution wind, gradient, vertical, second;
            for (int y = -14000; y <= 14000; y += 191) {
                for (int x = -14000; x <= 14000; x += 113) {
                    Point p{double(x) + 3.44, double(y) - 4.21};
                    p.z = t.ground(p) + h;
                    V3 a = w.sample(t, p, 0.);
                    V3 b = w.sample(t, p + step, 1. / 240.);
                    V3 c = w.sample(t, p - step, -1. / 240.);
                    V3 dv = (b - a) * 240.;
                    wind.add(length(a));
                    gradient.add(length(dv));
                    vertical.add(std::abs(dv.z));
                    second.add(length(b + c - 2 * a) * 240.);
                }
            }
            std::printf("AGL %.0f m · %zu locations · speed in m/s, differences scaled by 240/s\n",
                        h, wind.samples.size());
            wind.print("speed");
            gradient.print("change");
            vertical.print("vertical");
            second.print("2nd diff");
        }
    }
}
