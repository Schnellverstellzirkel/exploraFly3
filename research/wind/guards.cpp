#include "contact.lakes.hpp"
#include <chrono>
#include <cstdio>
#include <filesystem>

using namespace fly;

int main(int argc, char **) {
    const char *map[]{"assets/skye.efh",   "assets/olden.efh", "assets/canyon.efh",
                      "assets/tundra.efh", "assets/fjord.efh", "assets/dunes.efh"};
    int count = 0;
    for (auto &path : map) {
        if (!std::filesystem::exists(path)) {
            path = nullptr;
        } else {
            ++count;
        }
    }
    Terrain t;
    t.load(map, 3);
    std::vector<Lake> bodies;
    resident::Runs runs;
    runs.find(t, bodies);
    ContactLakes lakes;
    lakes.assign(t, runs.spans);
    size_t bytes = lakes.row.size() * 4 + lakes.spans.size() * sizeof(ContactLakes::Span);
    std::printf("Atlas %dx%d · %d populated · %zu lakes · %zu runs · %zu bytes\n", t.width,
                t.height, count, bodies.size(), runs.spans.size(), bytes);
    if (argc > 1) {
        std::array<double, 64> ms{};
        for (auto &v : ms) {
            auto start = std::chrono::steady_clock::now();
            ContactLakes guard;
            guard.assign(t, runs.spans);
            v = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() *
                1000;
        }
        std::sort(ms.begin(), ms.end());
        std::printf("Prepare guard ms median %.3f p95 %.3f p99 %.3f\n", ms[32], ms[60], ms[63]);
        std::array<double, 512> ns{};
        uint32_t seed = 38210u, sum = 0;
        for (auto &v : ns) {
            auto start = std::chrono::steady_clock::now();
            for (int i = 0; i < 128; ++i) {
                seed = 1664525u * seed + 1013904223u;
                sum += lakes.guard((seed & 65535) % t.width, (seed >> 16) % t.height);
            }
            v = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() *
                1.e9 / 128;
        }
        std::sort(ns.begin(), ns.end());
        std::printf("Four corners ns median %.2f p95 %.2f p99 %.2f · %u\n", ns[256], ns[486],
                    ns[506], sum);
        return 0;
    }
    std::vector<uint8_t> water;
    runs.mask(t.width, t.height, water);
    int errors = 0, wet = 0;
    for (int y = 0; y < t.height; y += 2) {
        for (int x = 0; x < t.width; x += 2) {
            unsigned bits = lakes.guard(x, y);
            auto p = water.data() + t.width * y + x;
            for (int i = 0; i < 4; ++i) {
                bool yes = p[(i & 1) + (i >> 1) * t.width] != 0;
                wet += yes;
                errors += yes != bool((bits >> i) & 1);
            }
        }
    }
    std::printf("Compared %zu R8 values · %d protected · %d errors\n", water.size(), wet, errors);
    return errors != 0;
}
