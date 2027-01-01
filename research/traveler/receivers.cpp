#include "traveler.hpp"
#include <cstdio>

using namespace fly;
using vec3 = V3;
#include "../../shaders/traveler.inc"
#include "../../shaders/traveler_shaft.inc"

// Read the same shaft and the actual tessellated receivers as the renderer.
// Sample the loft interiors away from moving silhouettes.
int main() {
    for (auto v : {hub, axis, right}) {
        std::printf("%.9g %.9g %.9g\n", v.x, v.y, v.z);
    }
    std::printf("%.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n", radius, pitchRoot, bladeLead,
                bladeBreak, wideChord, taper, tipStart, centreSlope, centreBend);
    auto mesh = traveler::interior();
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
        auto vertex = [&](size_t j) -> const traveler::Vertex & {
            return mesh.vertices[mesh.indices[i + j % 3]];
        };
        int part = int(vertex(0).point.w);
        if (part != Cowling && part != Felt) {
            continue;
        }
        for (size_t j = 0; j < 3; j++) {
            // Use all permutations of the area quadrature weights (4,1,1)/6.
            auto interpolate = [&](auto member) {
                auto p = [&](size_t k) { return (vertex(k).*member).xyz(); };
                return (p(j) * 4. + p(j + 1) + p(j + 2)) / 6.;
            };
            auto uv = interpolate(&traveler::Vertex::coordinates);
            bool enamel = part == Cowling;
            if (uv.y <= .12 || uv.y >= .87 || uv.x <= (enamel ? .25 : .37) ||
                uv.x >= (enamel ? .72 : .81)) {
                continue;
            }
            auto p = interpolate(&traveler::Vertex::point);
            std::printf("%d %.9g %.9g %.9g\n", int(enamel), p.x, p.y, p.z);
        }
    }
}
