#include "wind.hpp"
#include "lakes.hpp"
#include <cstdio>

using namespace fly;

namespace {
struct Distribution {
    double sum{}, vertical{}, horizontal{}, lifting{}, low{}, high{};
    int count{}, positive{}, events{};

    void add(V3 v, double previous) {
        low = std::min(low, v.z);
        high = std::max(high, v.z);
        sum += v.z;
        vertical += v.z * v.z;
        horizontal += v.x * v.x + v.y * v.y;
        if (v.z > .1) {
            events += previous <= .1;
            ++positive;
            lifting += v.z;
        }
        ++count;
    }

    void report(double h, double depth, double interval) const {
        std::printf("%4.0f m AGL · %.3f cores/depth · occupancy %.3f · mean %+.4f, core %.3f m/s · "
                    "range %+.3f %+.3f · rms vertical %.3f, horizontal %.3f m/s\n",
                    h, events * depth / (count * interval), double(positive) / count, sum / count,
                    lifting / std::max(1, positive), low, high, std::sqrt(vertical / count),
                    std::sqrt(horizontal / count));
    }
};

Terrain slope() {
    Terrain t;
    t.origin = {-10500, -10500};
    t.width = t.height = 2100;
    t.values.resize(t.width * t.height);
    for (int x = 0; x < t.width; ++x) {
        t.values[x] = uint16_t(std::round((128 + 250 + .02 * (t.origin.x + x * gridStep)) * 16));
    }
    for (int y = 1; y < t.height; ++y) {
        std::copy_n(t.values.begin(), t.width, t.values.begin() + y * t.width);
    }
    return t;
}

void lakes(const Terrain &t) {
    Lakes labels;
    labels.find(t);
    int total[2]{}, flat[2]{}, broad[2]{};
    for (int y = 16; y < t.height - 16; y += 6) {
        for (int x = 16; x < t.width - 16; x += 6) {
            int id = y * t.width + x, code = t.values[id];
            if (code <= 2050) {
                continue;
            }
            int votes = 0;
            for (int j = -1; j <= 1; ++j) {
                for (int i = -1; i <= 1; ++i) {
                    if (i || j) {
                        votes += std::abs(code - t.values[id + j * t.width + i]) <= 1;
                    }
                }
            }
            int low = code, high = code;
            for (int i : {-3, 3, 3 * t.width, -3 * t.width}) {
                low = std::min(low, int(t.values[id + i]));
                high = std::max(high, int(t.values[id + i]));
            }
            int lake = labels.water[id] > 127;
            ++total[lake];
            flat[lake] += votes >= 4;
            broad[lake] += high - low < 4;
        }
    }
    for (int i : {1, 0}) {
        std::printf("Source exclusion · %d %s samples · 30 m cross %.4f, 3×3 %.4f\n", total[i],
                    i ? "lake" : "land", double(broad[i]) / std::max(1, total[i]),
                    double(flat[i]) / std::max(1, total[i]));
    }
}
} // namespace

int main(int argc, char **) {
    Wind day, night;
    night.sun = -zenith;
    for (auto asset : {"slope", "assets/olden.efh", "assets/fjord.efh", "assets/skye.efh"}) {
        Terrain t;
        std::puts(asset);
        if (asset[0] == 's') {
            t = slope();
        } else {
            t.load({&asset, 1}, 1);
            lakes(t);
        }
        double depth = 920. + 500. * day.sun.z;
        for (double ratio : {.04, .1, .25, .4, .6, .85}) {
            Distribution d;
            double h = depth * ratio;
            for (int y = -8000; y <= 8000; y += argc > 1 ? 119 : 823) {
                double previous = 0;
                for (int x = -8000; x <= 8000; x += 10) {
                    Point p{double(x) + 3.44, double(y) - 4.21};
                    p.z = t.ground(p) + h;
                    V3 v = day.sample(t, p, 1200.) - night.sample(t, p, 1200.);
                    d.add(v, previous);
                    previous = v.z;
                }
            }
            d.report(h, depth, 10.);
        }
    }
}
