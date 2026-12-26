#include "lakes.hpp"
#include <cstdio>
#include <chrono>
using namespace fly;

int main() {
    Terrain t;
    Lakes l;
    t.width = 128;
    t.height = 96;
    t.origin = {0, 0, 0};
    t.values.resize(t.width * t.height);
    for (int y = 0; y < t.height; y++) {
        for (int x = 0; x < t.width; x++) {
            t.values[y * t.width + x] = x < 32                        ? 2017
                                        : x < 64 && y > 35 && y <= 65 ? (x < 48 ? 2600 : 2602)
                                        : x == 100                    ? 2500
                                                                      : 2400 + y + x;
        }
    }
    l.find(t);
    if (l.bodies.size() != 1 || l.bodies[0].cells != 960) {
        return 1;
    }
    t.loadFjord();
    auto begin = std::chrono::steady_clock::now();
    l.find(t);
    auto seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    int cells = 0;
    for (auto &a : l.bodies) {
        if (std::abs(a.centre.z - 796.5) < .2) {
            cells += a.cells;
        }
    }
    printf("Lakes · %zu bodies · %.2f km² Vatnedalsvatnet at 796.5m · %.2f ms setup\n",
           l.bodies.size(), cells * .0001, seconds * 1e3);
    auto m = mirrorPlane(
        l.bodies, Camera{{-6975.78, -5372.67, 1597.65}, orientation(rad(-2.39), rad(-33.62))});
    printf("Reflection at %.2f m, weight %.4f\n", m.level, m.weight);
    if (m.level != 796.5 || m.weight < .95) {
        return 3;
    }
    auto sea = mirrorPlane(l.bodies, Camera{{7200., 9690., 680.}, orientation(rad(-66), rad(-12))});
    printf("Sea level %.2f weight %.2f\n", sea.level, sea.weight);
    if (sea.level != 0.) {
        return 4;
    }
    return cells > 13000 && cells < 15400 ? 0 : 2;
}
