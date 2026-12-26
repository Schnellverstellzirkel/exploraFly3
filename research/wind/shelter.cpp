// Offline quadrature selection. Uses no game state beyond the terrain input.
#include "wind.hpp"
#include <array>
#include <cstdio>

using namespace fly;

namespace {
constexpr int steps = 180, spacing = 10;
using Samples = std::array<float, steps + 1>;
using Sites = std::vector<Samples>;
using Taps = std::vector<int>;

Sites transects(const char *path, bool training, bool sea) {
    Terrain t;
    t.load({&path, 1}, 1);
    V3 down = water::Breeze{}.direction;
    Sites result;
    for (int y = -14000; y <= 14000; y += 201) {
        for (int x = -14000; x <= 14000; x += 107) {
            if (bool((x + y) & 1) != training) {
                continue;
            }
            Point p{double(x), double(y), 10.};
            p.z += t.ground(p);
            if (p.z > 10.) {
                if (sea) {
                    continue;
                }
                p.z += (x + y) % 101 + 101.;
            }
            Samples row{};
            for (int i = 1; i <= steps; ++i) {
                double d = i * spacing;
                double slope = (t.ground(p - down * d) - p.z) / (d + 45.);
                double a = std::clamp((slope - .03) / .58, 0., 1.);
                row[i] = float(a * a * (3 - 2 * a));
                row[0] = std::max(row[0], row[i]); // dense reference
            }
            result.push_back(row);
        }
    }
    return result;
}

double covered(const Samples &s, const Taps &taps) {
    double best = 0;
    for (int i : taps) {
        best = std::max(best, double(s[i / spacing]));
    }
    return best;
}

int extra(const Sites &sites, const Taps &taps) {
    std::array<double, steps + 1> loss{};
    for (const auto &s : sites) {
        double got = covered(s, taps);
        if (s[0] > got) {
            for (int k = 1; k <= steps; ++k) {
                double miss = s[0] - std::max(got, double(s[k]));
                loss[k] += miss * miss * (.01 + miss * miss);
            }
        }
    }
    return spacing * int(std::min_element(loss.begin() + 1, loss.end()) - loss.begin());
}

Taps select(const Sites &sites, size_t count, bool sea) {
    Taps taps = sea ? Taps{} : Taps{30, 60, 90, 150, 270, 810};
    auto fixed = taps.size();
    while (taps.size() < count) {
        taps.push_back(extra(sites, taps));
    }
    for (int k = 0; k < 10; ++k) {
        auto previous = taps;
        for (size_t i = fixed; i < count; ++i) {
            taps[i] = taps.back();
            taps.pop_back();
            int d = extra(sites, taps);
            taps.push_back(d);
            std::swap(taps[i], taps.back());
        }
        if (previous == taps) {
            break;
        }
    }
    std::sort(taps.begin(), taps.end());
    return taps;
}

void score(const Sites &sites, const Taps &taps) {
    double mse = 0, peak = 0;
    for (const auto &s : sites) {
        double error = .68 * water::Breeze{}.speed * (s[0] - covered(s, taps));
        mse += error * error;
        peak = std::max(peak, error);
    }
    std::printf("  %.4f rms %.4f max", std::sqrt(mse / sites.size()), peak);
}
} // namespace

int main(int argc, char **) {
    bool sea = argc > 1;
    auto training = transects("assets/fjord.efh", true, sea);
    auto fjord = transects("assets/fjord.efh", false, sea);
    auto olden = transects("assets/olden.efh", false, sea);
    auto test = [&](Taps taps) {
        std::printf("%2zu · fjord", taps.size());
        score(fjord, taps);
        std::printf("  olden");
        score(olden, taps);
        std::printf("  taps");
        for (int d : taps) {
            std::printf(" %d", d);
        }
        std::puts("");
    };
    test({30, 90, 270, 540, 810, 1350});
    test({30, 60, 90, 150, 210, 270, 390, 540, 680, 810, 1080, 1350, 1800});
    for (int n : (sea ? Taps{1, 2, 3, 4, 5, 6, 8} : Taps{6, 8, 10, 12, 14, 16, 20, 24})) {
        test(select(training, n, sea));
    }
}
