#include "air.hpp"
#include <chrono>
#include <cstdio>
using namespace fly;
using namespace fly::air;

int main() {
    using namespace std::chrono;
    Sun sun;
    sun.build();
    Scatter a, b;
    auto start = steady_clock::now();
    a.build(sun);
    double ms = duration<double, std::milli>(steady_clock::now() - start).count();
    b.build(sun, 24, 7, 60);
    double worst = 0, avg = 0;
    for (size_t i = 0; i < a.pixels.size(); i++) {
        auto v = a.pixels[i].xyz();
        if (!(v.x >= 0 && v.y >= 0 && v.z >= 0 && length(v) < .2)) {
            return 1;
        }
        double e = length(v - b.pixels[i].xyz());
        worst = std::max(worst, e);
        avg += e;
    }
    auto lit = a.atHeight(0, 1), evening = a.atHeight(0, .01);
    printf("Multiple scattering %.2f ms · mean %.6f peak %.6f · overhead [%.4f %.4f %.4f] low sun "
           "[%.4f %.4f %.4f]\n",
           ms, avg / a.pixels.size(), worst, lit.x, lit.y, lit.z, evening.x, evening.y, evening.z);
    return worst < .002 && avg / a.pixels.size() < .0003 && lit.z > lit.x && lit.y > evening.y ? 0
                                                                                               : 2;
}
