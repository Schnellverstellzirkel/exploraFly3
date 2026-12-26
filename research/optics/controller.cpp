#include "optics.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>

using Histogram = fly::LightMeter::Histogram;
using Estimate = fly::V3;
constexpr unsigned mass = 2048 * 1024;

Estimate overlap(const Histogram &h) {
    double area = 0, dark = 0, middle = 0, bright = 0;
    for (int i = 0; i < 64; i++) {
        double start = area;
        area += h[i];
        auto in = [&](double l, double u) {
            return std::max(0., std::min(area, u * mass) - std::max(start, l * mass));
        };
        double stop = (i - 44) * .25;
        dark += in(.005, .04) * stop;
        middle += in(.10, .90) * stop;
        bright += in(.96, .995) * stop;
    }
    return {dark / (mass * .035), middle / (mass * .8), bright / (mass * .035)};
}

Estimate integral(const Histogram &h) {
    constexpr double cuts[] = {mass * .005, mass * .04, mass * .10,
                               mass * .90,  mass * .96, mass * .995};
    double prefix[6]{};
    unsigned samples = 0, sum = 0, k = 0;
    for (unsigned i = 0; i < 64 && k < 6; i++) {
        unsigned count = h[i];
        unsigned next = samples + count;
        while (k < 6 && next >= cuts[k]) {
            prefix[k] = sum + i * (cuts[k] - samples);
            k++;
        }
        samples = next;
        sum += count * i;
    }
    return {(prefix[1] - prefix[0]) * (.25 / (mass * .035)) - 11,
            (prefix[3] - prefix[2]) * (.25 / (mass * .8)) - 11,
            (prefix[5] - prefix[4]) * (.25 / (mass * .035)) - 11};
}

template <class Fun> void time(const char *label, Fun fn, const std::vector<Histogram> &all) {
    auto now = std::chrono::steady_clock::now;
    Estimate digest{};
    std::vector<double> ts;
    for (unsigned r = 0; r < 151; r++) {
        auto start = now();
        for (unsigned i = 0; i < all.size(); i++) {
            digest += fn(all[(r * 137 + i) % all.size()]);
        }
        auto finish = now();
        if (r > 0) {
            ts.push_back(std::chrono::duration<double, std::nano>(finish - start).count() /
                         all.size());
        }
    }
    std::sort(ts.begin(), ts.end());
    printf("%s mean batch p50/95/99 %.2f %.2f %.2f ns, hash %.6f\n", label, ts[75], ts[142],
           ts[148], digest.y);
}

int main() {
    std::mt19937 mt(20261226);
    std::vector<Histogram> all(2048);
    double worst = 0;
    for (unsigned i = 0; i < all.size(); i++) {
        auto &h = all[i];
        unsigned remaining = mass;
        switch (i % 4) {
        case 0:
            h[mt() % 64] = mass;
            break;
        case 1:
            for (unsigned j = 0; j < 2048; j++) {
                h[mt() % 64] += 1024;
            }
            break;
        case 2:
            for (unsigned j = 0; j < 2048; j++) {
                h[(mt() % 21) + (mt() % 21) + (mt() % 21)] += 1024;
            }
            break;
        case 3:
            for (int j = 0; j < 16; j++) {
                unsigned added = mt() % remaining;
                h[mt() % 64] += added;
                remaining -= added;
            }
            h[mt() % 64] += remaining;
        }
        auto d = integral(h) - overlap(h);
        worst = std::max({worst, std::abs(d.x), std::abs(d.y), std::abs(d.z)});
    }
    printf("Worst EV difference %.3g over %zu histograms\n", worst, all.size());
    time("overlap", overlap, all);
    time("prefix", integral, all);
    return worst > 1e-10;
}
