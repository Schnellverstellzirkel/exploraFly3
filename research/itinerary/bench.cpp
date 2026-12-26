#include "trial.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>
using namespace fly;
using namespace fly::itinerary;

namespace {
using Clock = std::chrono::steady_clock;

template <class F> void measure(std::string_view name, int n, int batch, F query) {
    std::vector<double> ns(n);
    double sum = 0;
    for (int i = -256; i < n; ++i) {
        auto start = Clock::now();
        for (int j = 0; j < batch; ++j) {
            sum += query(unsigned((i + 256) * batch + j));
        }
        auto end = Clock::now();
        if (i >= 0) {
            ns[i] = std::chrono::duration<double, std::nano>(end - start).count() / batch;
        }
    }
    std::sort(ns.begin(), ns.end());
    std::printf("%-26.*s %4d × %3d · %.2f / %.2f / %.2f ns · %.4f\n", int(name.size()), name.data(),
                n, batch, ns[n / 2], ns[n * 95 / 100], ns[n * 99 / 100], sum);
}
} // namespace

int main() try {
    std::printf("%zu bytes/route, table %zu bytes · p50 / p95 / p99\n", sizeof(Route),
                sizeof(routes));
    Terrain atlas;
    atlas.width = 3 * gridSide;
    atlas.height = 2 * gridSide;
    atlas.origin = {-1.5 * regionWidth, -1.5 * regionWidth, 0};
    constexpr Region order[]{Region::skye,   Region::olden, Region::canyon,
                             Region::tundra, Region::fjord, Region::dunes};
    for (unsigned i = 0; i < 6; ++i) {
        atlas.regions.set(i % 3, i / 3, order[i]);
    }
    measure("atlas lookup", 4096, 128, [&](unsigned i) {
        const auto &r = routes[i % routes.size()];
        auto p = r.position(atlas).value();
        return p.x + p.y + p.z;
    });
    measure("atlas lookup and sun", 4096, 128, [&](unsigned i) {
        const auto &r = routes[i % routes.size()];
        auto p = r.position(atlas).value() + r.sun();
        return p.x + p.y + p.z;
    });
    for (unsigned id = 0; id < filenames.size(); ++id) {
        Region region = Region(id);
        if (std::none_of(routes.begin(), routes.end(),
                         [&](const Route &r) { return r.region == region; })) {
            continue;
        }
        Terrain field;
        std::string path = "assets/" + std::string(filenames[id]);
        const char *map = path.c_str();
        field.load({&map, 1}, 1, atlasCentre(region));
        for (const Route &r : routes) {
            if (r.region != region) {
                continue;
            }
            measure(r.name, 2048, 1, [&](unsigned i) {
                Flight sim(field, r, i * Timeline::step);
                return sim.a.location.z + sim.a.velocity.x + sim.a.alpha;
            });
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
