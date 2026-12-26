#include "loft.hpp"
#include <cstdio>
using namespace fly;
using namespace fly::wyvern;

int main() {
    Loft<6> stations({{{-.2, {.4, 1, .05}},
                       {0, {.98, .9, .03}},
                       {.05, {1, .8, .025}},
                       {3, {.02, .15, .025}},
                       {4, {.12, .1, .03}},
                       {5, {.11, .1, .01}}}});
    for (int i = 0; i < 5; i++) {
        auto a = stations.stations[i], b = stations.stations[i + 1];
        for (int j = 0; j <= 300; j++) {
            auto p = stations(std::lerp(a.u, b.u, j / 300.));
            auto diff = hadamard(p - a.dims, p - b.dims);
            if (!(diff.x < 1e-13 && diff.y < 1e-13 && diff.z < 1e-13)) {
                return 1;
            }
        }
    }
    double minDot = 1;
    for (double size : {1., .01, .001}) {
        Builder b;
        b.ellipsoid(paint, {}, V3{3., .1, .4} * size, 32, 20);
        for (auto &v : b.vertices) {
            auto n = unit(hadamard(v.point.xyz(), {1. / 9, 100., 6.25}));
            minDot = std::min(minDot, dot(n, v.normal.xyz()));
        }
    }
    printf("Loft · 1505 bounded samples · min normal dot %.10f\n", minDot);
    return minDot > .99999 ? 0 : 2;
}
