#include "traveler.hpp"
#include <cstdio>

using namespace fly;
#include "../../shaders/traveler.inc"

// Keep the same physical edge stations for every candidate in one run.
int main() {
    auto mesh = traveler::interior();
    for (const auto &v : mesh.vertices) {
        auto p = v.point, uv = v.coordinates;
        if (p.w == Felt && (uv.y == 0.f || uv.y == 1.f)) {
            std::printf("%.9g %.9g %.9g %.9g %.9g\n", uv.x, uv.y, p.x, p.y, p.z);
        }
    }
}
