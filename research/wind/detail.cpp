#include "contact.detail.hpp"
#include <chrono>
#include <cstdio>
#include <filesystem>

using namespace fly;

namespace {
double sample() {
    static uint32_t seed = 99431u;
    seed = 1664525u * seed + 1013904223u;
    return (seed + .5) / 4294967296.;
}

bool check(const char *file) {
    Terrain t;
    t.load({&file, 1}, 1, {0x1p28 + .5, -0x1p28 - .5});
    std::vector<Lake> lakes;
    std::vector<uint8_t> water;
    resident::Runs runs;
    runs.find(t, lakes);
    runs.mask(t.width, t.height, water);
    ContactLakes guard;
    guard.assign(t, runs.spans);
    ContactSurface surface{&guard};
    contact::VertexCache cache(t, surface);
    double heightError = 0., cacheError = 0., linear = 0., mask = 0., gap = 0.;
    int errors = 0, probes = 0;
    for (int k = 0; k < 65536; ++k) {
        double x = (t.width - 2) * sample(), y = (t.height - 2) * sample();
        bool shore = k % 4 == 0 && !runs.spans.empty();
        if (shore) {
            auto r = runs.spans[int(sample() * runs.spans.size())];
            x = r.left + sample() * 8. - 4.;
            y = r.y + sample() * 4. - 2.;
        }
        Point p = t.origin + V3{x * gridStep, y * gridStep, 0.};
        double truth = std::max(0., erosion::ground(t, p.x, p.y, water, 1. / contact::cuts).height);
        heightError = std::max(heightError, std::abs(contactHeight(t, p, surface) - truth));
        cacheError = std::max(cacheError, std::abs(contact::ground(t, p, cache) - truth));
        linear = std::max(linear, std::abs(contact::ground(t, p) - truth));
        mask = std::max(mask, std::abs(contactHeight(t, p) - truth));
        if (shore && k % 256 == 0) {
            Airframe a, b;
            a.location = p + zenith * (truth + 12.);
            a.pose = attitude(pi * sample(), .15, .22);
            b = a;
            b.location.z -= 13.;
            auto hit = sweepTerrain(t, a, b, surface);
            if (!hit) {
                ++errors;
                continue;
            }
            ++probes;
            p = hit.point;
            double level =
                std::max(0., erosion::ground(t, p.x, p.y, water, 1. / contact::cuts).height);
            gap = std::max(gap, std::abs(level - p.z));
        }
    }
    std::printf("%-20s ref %.3g m · cached %.3g m · max erosion %.4f m · lake mask %.4f m · %d "
                "shore contacts gap %.4g m · %d errors\n",
                file, heightError, cacheError, linear, mask, probes, gap, errors);
    return heightError < 1.e-7 && cacheError < 1.e-7 && gap < 1.e-5 && errors == 0;
}
} // namespace

int main() {
    bool pass = true;
    for (auto path : {"assets/fjord.efh", "assets/olden.efh", "assets/skye.efh", "assets/dunes.efh",
                      "assets/canyon.efh", "assets/tundra.efh"}) {
        if (std::filesystem::exists(path)) {
            pass &= check(path);
        }
    }
    return !pass;
}
